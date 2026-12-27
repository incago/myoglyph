// Short, user-initiated transport diagnostic. Never sends application data.
// Keep central callbacks and handles separate from the phone HID peripheral.
#include "band_probe.h"
#include "neural_band/port.h"
#include <stdatomic.h>
#include <strings.h>
#include "nimble/nimble_port.h"
#include "host/ble_hs.h"
#include "host/ble_l2cap.h"

static const ble_uuid16_t service=BLE_UUID16_INIT(0xfeb8);
static const ble_uuid128_t port=BLE_UUID128_INIT(
    0x1a,0xcc,0xf8,0x1d,0xe0,0xe2,0x4e,0xb3,0xaa,0x42,0xb6,0x82,0x7c,0xda,0x41,0x2d);
static atomic_int state;
static atomic_bool pending;
static struct ble_npl_event command;
static uint8_t own_type;
static bool confirmed;

// The NimBLE host queue owns everything below.
static struct ble_npl_callout timeout;
static uintptr_t epoch;
static uint16_t conn=BLE_HS_CONN_HANDLE_NONE, first, last, value_handle;
static ble_addr_t peer;
static bool found, multiple;
static band_state result;

band_state band_probe_read(void) { return atomic_load(&state); }
const char *band_probe_label(band_state s) {
    static const char *const labels[]={
        "--","SCAN","NONE","MULTIPLE","FOUND?","LINK","GATT","PSM","CoC","CLOSING",
        "CoC OK","TIMEOUT","NO FEB8","NO PSM","CoC FAIL","FAILED"
    };
    return (unsigned)s<sizeof(labels)/sizeof(*labels) ? labels[s] : "--";
}
static void finish(band_state s) {
    ble_npl_callout_stop(&timeout);
    ++epoch;
    peer=(ble_addr_t){0};
    conn=BLE_HS_CONN_HANDLE_NONE;
    state=s;
}
void band_probe_reset(void) { finish(BAND_IDLE); }
static void close_link(band_state s) {
    if(state==BAND_CLOSE && s!=result) return;
    result=s;
    state=BAND_CLOSE;
    int rc=ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);
    if(rc==BLE_HS_ENOTCONN) finish(s);
    else ble_npl_callout_reset(&timeout,ble_npl_time_ms_to_ticks32(2000));
}
static void expired(struct ble_npl_event *ev) {
    if(state==BAND_CONFIRM) finish(BAND_IDLE);
    else if(state==BAND_CLOSE) close_link(result);
    else if(conn!=BLE_HS_CONN_HANDLE_NONE) close_link(BAND_TIMEOUT);
}
static bool current(uint16_t handle,void *arg,band_state expected) {
    return (uintptr_t)arg==epoch && handle==conn && band_probe_read()==expected;
}
static int channel_event(struct ble_l2cap_event *e,void *arg) {
    if(e->type==BLE_L2CAP_EVENT_COC_DATA_RECEIVED) os_mbuf_free_chain(e->receive.sdu_rx);
    if(e->type==BLE_L2CAP_EVENT_COC_CONNECTED && current(e->connect.conn_handle,arg,BAND_CHANNEL))
        close_link(e->connect.status ? BAND_NO_CHANNEL : BAND_OK);
    return 0;
}
static int read_port(uint16_t handle,const struct ble_gatt_error *err,struct ble_gatt_attr *attr,void *arg) {
    if(!current(handle,arg,BAND_PORT)) return 0;
    uint8_t bytes[2];
    if(err->status || !attr || attr->handle!=value_handle || !attr->om ||
       OS_MBUF_PKTLEN(attr->om)!=2 || os_mbuf_copydata(attr->om,0,2,bytes) || !band_psm(bytes,2)) {
        close_link(BAND_NO_PORT);
        return 0;
    }
    state=BAND_CHANNEL;
    struct os_mbuf *rx=ble_hs_mbuf_att_pkt();
    if(!rx) { close_link(BAND_NO_CHANNEL); return 0; }
    // IDF 5.5.4 consumes the SDU on channel allocation (including allocation failure).
    int rc=ble_l2cap_connect(handle,band_psm(bytes,2),256,rx,channel_event,arg);
    if(rc==BLE_HS_ENOTCONN) os_mbuf_free_chain(rx);
    if(rc) close_link(BAND_NO_CHANNEL);
    return 0;
}
static int characteristic(uint16_t handle,const struct ble_gatt_error *err,
                          const struct ble_gatt_chr *chr,void *arg) {
    if(!current(handle,arg,BAND_PORT)) return 0;
    if(!err->status && chr && !value_handle && (chr->properties & BLE_GATT_CHR_PROP_READ)) {
        value_handle=chr->val_handle;
    } else if(err->status!=BLE_HS_EDONE || !value_handle ||
              ble_gattc_read(handle,value_handle,read_port,arg)) close_link(BAND_NO_PORT);
    return 0;
}
static int discover(uint16_t handle,const struct ble_gatt_error *err,
                    const struct ble_gatt_svc *svc,void *arg) {
    if(!current(handle,arg,BAND_SERVICE)) return 0;
    if(!err->status && svc && !first) {
        first=svc->start_handle;
        last=svc->end_handle;
    } else if(err->status==BLE_HS_EDONE && first) {
        state=BAND_PORT;
        if(ble_gattc_disc_chrs_by_uuid(handle,first,last,&port.u,characteristic,arg)) close_link(BAND_NO_PORT);
    } else close_link(BAND_NO_SERVICE);
    return 0;
}
static void candidate(const struct ble_gap_disc_desc *disc) {
    struct ble_hs_adv_fields f={0};
    if(disc->event_type!=BLE_HCI_ADV_RPT_EVTYPE_ADV_IND ||
       ble_hs_adv_parse_fields(&f,disc->data,disc->length_data)) return;
    bool matches=f.name && ((f.name_len>=9 && !strncasecmp((const char*)f.name,"Meta Band",9)) ||
                            (f.name_len>=16 && !strncasecmp((const char*)f.name,"Meta Neural Band",16)));
    for(int i=0;i<f.num_uuids16;i++) matches |= f.uuids16[i].value==0xfeb8;
    if(!matches) return;
    if(!found) { found=true; peer=disc->addr; }
    else if(ble_addr_cmp(&peer,&disc->addr)) multiple=true;
}
static int gap(struct ble_gap_event *e,void *arg) {
    if(e->type==BLE_GAP_EVENT_REPEAT_PAIRING) return BLE_GAP_REPEAT_PAIRING_IGNORE;
    if((uintptr_t)arg!=epoch) return 0;
    switch(e->type) {
        case BLE_GAP_EVENT_DISC:
            if(state==BAND_SCAN) candidate(&e->disc);
            break;
        case BLE_GAP_EVENT_DISC_COMPLETE:
            if(state!=BAND_SCAN) break;
            if(multiple || !found) finish(multiple ? BAND_MULTIPLE : BAND_NONE);
            else {
                state=BAND_CONFIRM;
                if(ble_npl_callout_reset(&timeout,ble_npl_time_ms_to_ticks32(15000))) finish(BAND_ERROR);
            }
            break;
        case BLE_GAP_EVENT_CONNECT:
            if(e->connect.status) { finish(BAND_ERROR); break; }
            conn=e->connect.conn_handle;
            first=last=value_handle=0;
            state=BAND_SERVICE;
            if(ble_npl_callout_reset(&timeout,ble_npl_time_ms_to_ticks32(10000)) ||
               ble_gattc_disc_svc_by_uuid(conn,&service.u,discover,arg)) close_link(BAND_NO_SERVICE);
            break;
        case BLE_GAP_EVENT_PASSKEY_ACTION:
            close_link(BAND_ERROR);
            return BLE_HS_ENOTSUP;
        case BLE_GAP_EVENT_DISCONNECT:
            if(conn==e->disconnect.conn.conn_handle) finish(state==BAND_CLOSE ? result : BAND_ERROR);
            break;
    }
    return 0;
}
static void start(struct ble_npl_event *ev) {
    if(confirmed && state==BAND_CONFIRM) {
        ble_npl_callout_stop(&timeout);
        state=BAND_CONNECT;
        if(ble_gap_connect(own_type,&peer,10000,NULL,gap,(void*)++epoch)) finish(BAND_ERROR);
    } else if(!confirmed && !band_busy(state)) {
        struct ble_gap_disc_params p={.passive=1,.filter_duplicates=1};
        found=multiple=false;
        state=BAND_SCAN;
        if(ble_gap_disc(own_type,10000,&p,gap,(void*)++epoch)) finish(BAND_ERROR);
    }
    pending=false;
}
bool band_probe_start(uint8_t type,bool confirm) {
    if(band_busy(state) || atomic_exchange(&pending,true)) return false;
    own_type=type;
    confirmed=confirm;
    ble_npl_eventq_put(nimble_port_get_dflt_eventq(),&command);
    return true;
}
void band_probe_init(void) {
    ble_npl_event_init(&command,start,NULL);
    ble_npl_callout_init(&timeout,nimble_port_get_dflt_eventq(),expired,NULL);
}
