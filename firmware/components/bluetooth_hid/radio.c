#include "radio.h"
#include <string.h>
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "services/bas/ble_svc_bas.h"
#include "services/dis/ble_svc_dis.h"

void ble_store_config_init(void);
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static radio_status status;
// Unlike generation, this changes only at connection boundaries.
static uint32_t session;
static uint16_t host = BLE_HS_CONN_HANDLE_NONE, handles[3];
static uint8_t addr_type, subscribed, leds;
static bool secure, suspended;
static const uint8_t lengths[] = {8,4,2};
// Report IDs are carried in the GATT Report Reference descriptors.
static const uint8_t map[] = {
    5,1,9,6,0xa1,1,0x85,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,
    0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,
    5,8,0x19,1,0x29,5,0x95,5,0x75,1,0x91,2,0x95,1,0x75,3,0x91,1,
    5,7,0x19,0,0x29,0x91,0x15,0,0x26,0x91,0,0x95,6,0x75,8,0x81,0,0xc0,
    5,1,9,2,0xa1,1,0x85,2,9,1,0xa1,0,5,9,0x19,1,0x29,3,
    0x15,0,0x25,1,0x95,3,0x75,1,0x81,2,0x95,1,0x75,5,0x81,1,
    5,1,9,0x30,9,0x31,9,0x38,0x15,0x81,0x25,0x7f,0x75,8,0x95,3,0x81,6,0xc0,0xc0,
    5,0x0c,9,1,0xa1,1,0x85,3,0x15,0,0x26,0xff,3,0x19,0,0x2a,0xff,3,
    0x75,16,0x95,1,0x81,0,0xc0
};
static void refresh(void) {
    status.authenticated=secure;
    status.reports = secure && !suspended && !status.failed ? subscribed : 0;
    ++status.generation;
}
static int read_value(struct ble_gatt_access_ctxt *ctx, const void *p, int n) {
    return os_mbuf_append(ctx->om,p,n)==0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}
static int access_report(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctx, void *arg) {
    if(conn!=BLE_HS_CONN_HANDLE_NONE) {
        portENTER_CRITICAL(&lock);
        bool phone=conn==host;
        portEXIT_CRITICAL(&lock);
        if(!phone) return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
    }
    const int index=(intptr_t)arg;
    const uint8_t info[]={0x11,0x01,0,2}, empty[8]={0};
    if (ctx->op==BLE_GATT_ACCESS_OP_READ_DSC) {
        const uint8_t ref[]={index==3 ? 1 : index+1,index==3 ? 2 : 1};
        return read_value(ctx,ref,2);
    }
    if (ctx->op==BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint8_t v;
        if (OS_MBUF_PKTLEN(ctx->om)!=1 || os_mbuf_copydata(ctx->om,0,1,&v)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        if (index==3) leds=v;
        if (index==6) {
            if (v>1) return BLE_ATT_ERR_UNLIKELY;
            portENTER_CRITICAL(&lock);
            suspended=(v==0); refresh();
            portEXIT_CRITICAL(&lock);
        }
        return 0;
    }
    switch (index) {
        case 3: return read_value(ctx,&leds,1);
        case 4: return read_value(ctx,map,sizeof(map));
        case 5: return read_value(ctx,info,sizeof(info));
        default: return index<3 ? read_value(ctx,empty,lengths[index]) : BLE_ATT_ERR_UNLIKELY;
    }
}
#define READ (BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_READ_ENC)
#define REF(i) { {.uuid=BLE_UUID16_DECLARE(0x2908),.att_flags=BLE_ATT_F_READ|BLE_ATT_F_READ_ENC, .access_cb=access_report,.arg=(void*)(i)}, {0} }
static struct ble_gatt_dsc_def refs[4][2]={REF(0),REF(1),REF(2),REF(3)};
#define INPUT(i) { .uuid=BLE_UUID16_DECLARE(0x2a4d), .flags=READ|BLE_GATT_CHR_F_NOTIFY, .access_cb=access_report,.arg=(void*)(i),.descriptors=refs[i],.val_handle=&handles[i] }
static const struct ble_gatt_chr_def chars[]={
    {.uuid=BLE_UUID16_DECLARE(0x2a4a),.flags=READ,.access_cb=access_report,.arg=(void*)5},
    {.uuid=BLE_UUID16_DECLARE(0x2a4b),.flags=READ,.access_cb=access_report,.arg=(void*)4},
    {.uuid=BLE_UUID16_DECLARE(0x2a4c),.flags=BLE_GATT_CHR_F_WRITE_NO_RSP|BLE_GATT_CHR_F_WRITE_ENC,.access_cb=access_report,.arg=(void*)6},
    INPUT(0),INPUT(1),INPUT(2),
    {.uuid=BLE_UUID16_DECLARE(0x2a4d),.flags=READ|BLE_GATT_CHR_F_WRITE|BLE_GATT_CHR_F_WRITE_NO_RSP|BLE_GATT_CHR_F_WRITE_ENC,
     .access_cb=access_report,.arg=(void*)3,.descriptors=refs[3]}, {0}
};
static const struct ble_gatt_svc_def services[]={
    {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=BLE_UUID16_DECLARE(0x1812),.characteristics=chars},{0}
};
static void disconnected(void) {
    portENTER_CRITICAL(&lock);
    ++session;
    host=BLE_HS_CONN_HANDLE_NONE;
    status.connected=status.pairing=status.failed=secure=suspended=false;
    status.pin=subscribed=0; refresh();
    portEXIT_CRITICAL(&lock);
}
static int gap(struct ble_gap_event *e, void *ctx) {
    struct ble_gap_conn_desc d;
    switch (e->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (e->connect.status) { disconnected(); break; }
            portENTER_CRITICAL(&lock);
            ++session;
            host=e->connect.conn_handle; status.connected=true; status.pairing=false; refresh();
            portEXIT_CRITICAL(&lock);
            ble_gap_security_initiate(e->connect.conn_handle);
            break;
        case BLE_GAP_EVENT_DISCONNECT: disconnected(); break;
        case BLE_GAP_EVENT_REPEAT_PAIRING: return BLE_GAP_REPEAT_PAIRING_IGNORE;
        case BLE_GAP_EVENT_PASSKEY_ACTION: {
            if (e->passkey.params.action!=BLE_SM_IOACT_DISP) return BLE_HS_ENOTSUP;
            struct ble_sm_io io={.action=BLE_SM_IOACT_DISP};
            io.passkey=esp_random()%1000000;
            portENTER_CRITICAL(&lock);
            status.pin=io.passkey+1;
            portEXIT_CRITICAL(&lock);
            return ble_sm_inject_io(e->passkey.conn_handle,&io);
        }
        case BLE_GAP_EVENT_ENC_CHANGE: {
            bool ok=!e->enc_change.status && !ble_gap_conn_find(e->enc_change.conn_handle,&d)
                && d.sec_state.encrypted && d.sec_state.authenticated;
            portENTER_CRITICAL(&lock);
            secure=ok; status.pin=0; refresh();
            portEXIT_CRITICAL(&lock);
            if (!ok) ble_gap_terminate(e->enc_change.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
            break;
        }
        case BLE_GAP_EVENT_SUBSCRIBE:
            portENTER_CRITICAL(&lock);
            for(int i=0;i<3;i++) if(e->subscribe.attr_handle==handles[i]) {
                if(e->subscribe.cur_notify) subscribed|=1u<<i;
                else subscribed&=~(1u<<i);
                refresh();
            }
            portEXIT_CRITICAL(&lock);
            break;
        case BLE_GAP_EVENT_ADV_COMPLETE:
            portENTER_CRITICAL(&lock); status.pairing=false; portEXIT_CRITICAL(&lock); break;
    }
    return 0;
}
radio_status radio_read(void) {
    portENTER_CRITICAL(&lock);
    radio_status snapshot=status;
    portEXIT_CRITICAL(&lock);
    snapshot.band=band_probe_read();
    return snapshot;
}
int radio_pair(void) {
    radio_status s=radio_read();
    if(!s.ready || s.connected || s.pairing || band_busy(s.band)) return BLE_HS_EBUSY;
    const char *name=ble_svc_gap_device_name();
    ble_uuid16_t hid=BLE_UUID16_INIT(0x1812);
    struct ble_hs_adv_fields f={0};
    f.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP;
    f.name=(uint8_t*)name; f.name_len=strlen(name); f.name_is_complete=1;
    f.uuids16=&hid; f.num_uuids16=1; f.uuids16_is_complete=1;
    f.appearance=0x03c1; f.appearance_is_present=1;
    int rc=ble_gap_adv_set_fields(&f);
    if(rc) return rc;
    struct ble_gap_adv_params p={.conn_mode=BLE_GAP_CONN_MODE_UND,.disc_mode=BLE_GAP_DISC_MODE_GEN};
    portENTER_CRITICAL(&lock); status.pairing=true; portEXIT_CRITICAL(&lock);
    rc=ble_gap_adv_start(addr_type,NULL,60000,&p,gap,NULL);
    if(rc) { portENTER_CRITICAL(&lock); status.pairing=false; portEXIT_CRITICAL(&lock); }
    return rc;
}
int radio_probe(bool confirm) {
    radio_status s=radio_read();
    if(!s.ready || s.pairing || !band_probe_start(addr_type,confirm)) return BLE_HS_EBUSY;
    return 0;
}
bool radio_send(uint32_t epoch, uint8_t id, const uint8_t *data, uint8_t n) {
    if(!id || id>3 || n!=lengths[id-1]) return false;
    portENTER_CRITICAL(&lock);
    uint16_t dest=host;
    uint32_t sending_session=session;
    bool ok=epoch==status.generation && (status.reports & (1u<<(id-1)));
    portEXIT_CRITICAL(&lock);
    if(!ok) return false;
    struct os_mbuf *om=ble_hs_mbuf_from_flat(data,n);
    if(om && !ble_gatts_notify_custom(dest,handles[id-1],om)) return true;
    // Quarantine even if termination is delayed. A subscription update
    // cannot restore output on a connection with uncertain key state.
    portENTER_CRITICAL(&lock);
    bool current=dest==host && sending_session==session;
    if(current) { status.failed=true; refresh(); }
    portEXIT_CRITICAL(&lock);
    if(current) ble_gap_terminate(dest,BLE_ERR_REM_USER_CONN_TERM);
    return false;
}
void radio_battery(uint8_t level) { if(level<=100 && radio_read().ready) ble_svc_bas_battery_level_set(level); }
static void sync_host(void) {
    if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0,&addr_type)) return;
    portENTER_CRITICAL(&lock); status.ready=true; portEXIT_CRITICAL(&lock);
}
static void reset_host(int reason) {
    band_probe_reset();
    disconnected();
    portENTER_CRITICAL(&lock); status.ready=false; portEXIT_CRITICAL(&lock);
}
static void run(void *arg) { nimble_port_run(); nimble_port_freertos_deinit(); }
int radio_init(void) {
    int rc=nimble_port_init();
    if(rc) return rc;
    band_probe_init();
    ble_hs_cfg.sync_cb=sync_host; ble_hs_cfg.reset_cb=reset_host;
    ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_sc=1; ble_hs_cfg.sm_mitm=1; ble_hs_cfg.sm_bonding=1;
    ble_hs_cfg.sm_our_key_dist=ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init(); ble_svc_gatt_init(); ble_svc_bas_init(); ble_svc_dis_init();
    if ((rc=ble_svc_gap_device_name_set("MyoGlyph")) || (rc=ble_gatts_count_cfg(services)) ||
        (rc=ble_gatts_add_svcs(services))) return rc;
    ble_store_config_init();
    nimble_port_freertos_init(run);
    return 0;
}
