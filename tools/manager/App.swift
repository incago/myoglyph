import SwiftUI
let ink=Color(red:0.07,green:0.14,blue:0.20)
let jade=Color(red:0,green:0.46,blue:0.39)
let mint=Color(red:0.38,green:0.92,blue:0.76)
let paper=Color(red:0.95,green:0.96,blue:0.97)
extension View {
    func card()->some View {
        self.padding(18).frame(maxWidth:.infinity,alignment:.leading)
            .background(.white,in:RoundedRectangle(cornerRadius:15))
            .overlay(RoundedRectangle(cornerRadius:15).stroke(ink.opacity(0.06)))
    }
    func primary()->some View { self.buttonStyle(.borderedProminent).controlSize(.large).tint(jade).foregroundStyle(.white) }
    func muted()->some View {self.font(.callout).foregroundStyle(.secondary)}
}

struct Plot:View {
    var samples:[[Int]]
    var simulated:Bool
    var body:some View {
        TimelineView(.animation(minimumInterval:1/24,paused:!simulated)) { time in
            Canvas { ctx,size in
                let step=size.height/8
                let phase=time.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy:10)*3
                for i in 0..<8 {
                    let mid=step*(Double(i)+0.5)
                    let color=i%2==0 ? mint : Color.cyan
                    ctx.draw(Text("0\(i+1)").font(.caption.monospaced()).foregroundColor(.white.opacity(0.72)),at:CGPoint(x:17,y:mid))
                    var axis=Path()
                    axis.move(to:CGPoint(x:38,y:mid));axis.addLine(to:CGPoint(x:size.width,y:mid))
                    ctx.stroke(axis,with:.color(.white.opacity(0.13)),lineWidth:1)
                    let row=i<samples.count ? samples[i] : []
                    if !simulated && row.isEmpty {continue}
                    let count=simulated ? 560:row.count
                    var trace=Path()
                    for j in 0..<count {
                        let x=Double(j)/Double(count-1)
                        let u=x*17+Double(i)*0.89+phase
                        let y:Double
                        if simulated {
                            let gain=0.05+0.88*pow(max(0,cos(u*0.63)),6)
                            y=gain*(0.53*sin(u*36)+0.31*cos(u*54)+0.16*sin(u*91))
                        } else {y=max(-1,min(1,Double(row[j]-32768)/450))}
                        let pt=CGPoint(x:38+x*(size.width-38),y:mid-step*0.46*y)
                        if j==0 {trace.move(to:pt)} else {trace.addLine(to:pt)}
                    }
                    ctx.stroke(trace,with:.color(color),lineWidth:1.25)
                }
            }
        }.padding(12).background(ink,in:RoundedRectangle(cornerRadius:14))
    }
}

struct Dashboard:View {
    @ObservedObject var s:Store
    @State private var confirmFlash=false
    @State private var acknowledge=false
    @State private var installPath=""
    @State private var confirmModel=false
    @State private var now=Date()
    var sidebar:some View {
        VStack(alignment:.leading,spacing:7){
            Label("MyoGlyph",systemImage:"waveform").font(.title2.bold()).foregroundStyle(mint)
            Text("StickS3  /  장치 관리").foregroundStyle(.white.opacity(0.7)).padding(.bottom,24)
            ForEach(Page.allCases,id:\.self){ p in
                Button {s.page=p} label:{
                    HStack(spacing:10){
                        Image(systemName:p.icon).frame(width:20)
                        Text(p.rawValue).font(.system(size:14,weight:.medium))
                        Spacer()
                    }.padding(12).foregroundStyle(s.page==p ? mint:.white)
                     .background(.white.opacity(s.page==p ? 0.12:0),in:RoundedRectangle(cornerRadius:10))
                     .contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
            Spacer()
            HStack(spacing:3){
                ForEach([true,false],id:\.self){ simulated in
                    Button {
                        guard simulated != s.virtual else {return}
                        s.virtual=simulated
                        s.switchDevice()
                        acknowledge=false
                    } label:{
                        Text(simulated ? "가상 장치":"USB").font(.callout.bold())
                            .frame(maxWidth:.infinity).padding(.vertical,8)
                            .foregroundStyle(simulated==s.virtual ? ink:.white)
                            .background(simulated==s.virtual ? mint:.clear,in:RoundedRectangle(cornerRadius:7))
                            .contentShape(Rectangle())
                    }.buttonStyle(.plain)
                }
            }.padding(3).background(.white.opacity(0.12),in:RoundedRectangle(cornerRadius:10)).disabled(s.busy)
            if !s.virtual {
                Picker("USB",selection:$s.port){
                    Text(s.ports.isEmpty ? "연결 대기":"포트 선택").tag("")
                    ForEach(s.ports,id:\.self){ Text($0.replacingOccurrences(of:"/dev/",with:"")).tag($0) }
                }.labelsHidden().environment(\.colorScheme,.dark).disabled(s.busy).onChange(of:s.port){_,_ in
                    s.clearBoard(); s.readings=[:]; s.updated = .distantPast; acknowledge=false
                }
            }
            Label(s.virtual ? "합성 상태 · 실물 미연결":s.connected ? "USB 후보 감지":"USB 자동 탐색",systemImage:"circle.fill")
                .font(.caption).foregroundStyle(mint).padding(.top,10)
        }.padding(21).frame(width:213).background(ink)
    }
    func item(_ name:String,_ value:String)->some View {
        HStack {Text(name).muted();Spacer();Text(value).fontWeight(.medium).monospacedDigit()}
    }
    func metric(_ title:String,_ value:String,_ note:String,_ icon:String)->some View {
        VStack(alignment:.leading,spacing:10){
            Label(title,systemImage:icon).foregroundStyle(jade)
            Text(value).font(.system(size:24,weight:.semibold,design:.rounded)).monospacedDigit()
            Text(note).muted()
        }.card()
    }
    func diagnose(){s.run("diagnose")}
    var home:some View {
        let r=s.readings
        let dash="—"
        let p=r["power"] ?? -1
        let band=["미시험","탐색","미발견","여러 장치","선택 대기","연결","GATT","PSM","CoC","종료 중","CoC 개설","시간 초과","서비스 없음","PSM 없음","CoC 실패","오류"]
        let fresh=s.virtual || now.timeIntervalSince(s.updated)<5
        return VStack(alignment:.leading,spacing:16){
            HStack{
                VStack(alignment:.leading,spacing:6){
                    Text(s.virtual ? "가상 StickS3":s.connected ? (r.isEmpty ? "StickS3 · USB 후보":"StickS3 · USB"):"장치 연결 대기").font(.title2.bold())
                    Text(s.virtual ? "합성 예제 · 센서와 메모리 값은 시연용입니다.":r.isEmpty ? "USB 상태 수신을 시작하세요.":fresh ? "최근 상태 수신 · "+s.updated.formatted(date:.omitted,time:.standard):"마지막 수신값 · 최신 상태 미확인").muted()
                }
                Spacer()
                if !s.virtual {Button("30초 상태 수신"){s.run("usb")}.disabled(!s.connected || s.busy)}
                Button("자동 진단"){diagnose()}.primary().disabled(s.busy || (!s.virtual && !s.connected))
            }.card()
            HStack(spacing:12){
                metric("배터리",p<0 ? dash:"\(p)%","보드 잔량","battery.75percent")
                metric("내부 힙",r["heap"].map{"\($0/1024) KiB"} ?? dash,"현재 가용 공간","memorychip")
                metric("입력",r["armed"].map{$0==0 ? "잠금":"활성"} ?? dash,"전송 오류 "+(r["errors"].map(String.init) ?? dash),"keyboard")
            }
            HStack(alignment:.top,spacing:12){
                VStack(alignment:.leading,spacing:14){
                    Text("연결 경로").font(.headline)
                    item("BLE 스택",r["ble"].map{$0==1 ? "준비":"미준비"} ?? dash)
                    item("휴대폰",r.isEmpty ? dash:r["secure"]==1 ? "보안 연결":r["host"]==1 ? "인증 대기":"미연결")
                    item("키보드 HID",r["hid"].map{$0&1==1 ? "구독 중":"미구독"} ?? dash)
                    item("밴드 채널",r["band"].map{band[$0]} ?? dash)
                }.card()
                VStack(alignment:.leading,spacing:14){
                    Text("진단과 자원").font(.headline)
                    item("펌웨어",r["diag"].map{$0==1 ? "합성 진단":"일반"} ?? dash)
                    item("자가 검사",r["diag"]==1 ? "\((r["checks"] ?? 0).nonzeroBitCount) / 7":dash)
                    item("최소 힙",r["min"].map{"\($0/1024) KiB"} ?? dash)
                    item("스택 여유",r["stack"].map{"\($0) B"} ?? dash)
                }.card()
            }
            HStack{
                Text(s.virtual ? "8채널 합성 파형":"EMG 별도 수신").font(.headline)
                Spacer()
                Button("근전도 보기"){s.page = .signal}
            }
            if s.virtual { Plot(samples:[],simulated:true).frame(height:172) }
            else { Text("USB 상태에 EMG 파형은 포함되지 않습니다. 실제 EMG는 등록된 밴드에서 직접 받거나 저장 파일로 확인하세요.").muted() }
        }
    }
    var signal:some View {
        VStack(alignment:.leading,spacing:16){
            HStack{
                Text(s.origin.isEmpty ? (s.virtual ? "가상 파형":"신호 대기"):s.origin).font(.headline)
                Spacer()
                Button("파형 비우기"){s.wave=[];s.origin=""}
                Button("JSONL 재생"){s.openFile(["jsonl"]){s.run("replay",["file":$0])}}
            }.disabled(s.busy)
            Plot(samples:s.wave,simulated:s.virtual && s.wave.isEmpty).frame(height:330)
            Text(s.wave.isEmpty ? (s.virtual ? "가상 모드의 파형은 동작을 설명하기 위한 예시입니다.":"밴드에서 직접 수신하거나 JSONL 기록을 선택하세요."):"500 ms 구간 · 8채널 · 2,048 Hz · 8표본마다 중심값에서 가장 먼 값 표시 · ±450 ADC 범위").muted()
            if !s.virtual {
                VStack(alignment:.leading,spacing:10){
                    Text("등록된 본인 밴드에서 직접 수신").font(.headline)
                    SecureField("Mac에 등록한 밴드 UUID",text:$s.device)
                    Button("30초간 신호 확인"){s.run("live",["device":s.device]);s.device=""}.primary().disabled(s.device.isEmpty)
                    Text("Mac의 Bluetooth를 사용합니다. 신뢰 확인 실패나 패킷 누락 시 중단하며 신호를 저장하지 않습니다.").muted()
                }.card().disabled(s.busy)
            }
        }
    }
    var history:some View {
        VStack(alignment:.leading,spacing:14){
            HStack{
                Button("진단 실행"){diagnose()}.primary().disabled(s.busy || (!s.virtual && !s.connected))
                Button("새로고침"){s.reloadHistory()}
                Spacer()
                Text("최근 \(s.history.count)건 · 이 Mac에만 저장").muted()
            }
            if let e=s.report {
                Picker("기록",selection:$s.selected){
                    ForEach(s.history){item in Text(item.report.time+" · "+item.report.source).tag(item.id)}
                }
                HStack{
                    Text(e.report.summary).font(.headline)
                    Spacer()
                    Button("HTML 열기"){NSWorkspace.shared.open(e.file.deletingPathExtension().appendingPathExtension("html"))}
                    Button("폴더 보기"){NSWorkspace.shared.activateFileViewerSelecting([e.file])}
                }.card()
                VStack(spacing:9){
                    ForEach(Array(e.report.checks.enumerated()),id:\.offset){_,c in
                        HStack(alignment:.top){
                            Image(systemName:c.state=="ok" ? "checkmark.circle.fill":c.state=="fail" ? "xmark.circle.fill":"exclamationmark.circle")
                                .foregroundStyle(c.state=="ok" ? jade:c.state=="fail" ? .red:.orange)
                            Text(c.name).frame(width:120,alignment:.leading)
                            Text(c.detail).muted().frame(maxWidth:.infinity,alignment:.leading)
                        }
                        Divider()
                    }
                }.card()
            } else {Text("아직 보고서가 없습니다. 가상 장치로 진단을 실행해 보세요.").card()}
        }
    }
    var firmware:some View {
        VStack(alignment:.leading,spacing:18){
            VStack(alignment:.leading,spacing:13){
                Text("ESP32-S3 · 8 MB").font(.title3.bold())
                Picker("이미지",selection:$s.edition){
                    Text("Base").tag("base");Text("한국어 · KO").tag("ko");Text("Research").tag("diagnostic")
                }.pickerStyle(.segmented).onChange(of:s.edition){_,_ in s.digest="";acknowledge=false}
                Text(s.edition=="diagnostic" ? "Synthetic data · 합성 진단 전용" : s.edition=="ko" ? "Korean · 한글 글꼴, 두벌식과 교정 사전" : "No language data · 언어 데이터 미포함").muted()
                HStack{
                    Button("빌드 및 검사"){s.run("build")}.primary()
                    Button("기존 이미지 검사"){s.run("inspect")}
                }
                if !s.digest.isEmpty {
                    ProgressView(value:Double(s.imageBytes),total:1536000)
                    item("앱 크기","\(s.imageBytes) / 1,536,000 B")
                    item("이미지 식별값",String(s.digest.prefix(16)))
                }
            }.card()
            VStack(alignment:.leading,spacing:14){
                Text("실물 보드에 설치").font(.headline)
                Text("USB 모드에서 대상 포트와 이미지를 확인하세요. 설치 중에는 케이블을 빼거나 앱을 종료하지 마세요.").muted()
                Toggle("선택한 포트가 본인의 StickS3 K150임을 확인했습니다.",isOn:$acknowledge)
                Button("설치 내용 확인…"){confirmFlash=true}.disabled(s.digest.isEmpty || !acknowledge || !s.connected || s.readings["armed"]==1)
            }.card().disabled(s.virtual)
        }.disabled(s.busy)
        .alert("기존 펌웨어를 교체하시겠습니까?",isPresented:$confirmFlash){
            Button("취소",role:.cancel){}
            Button("설치",role:.destructive){
                acknowledge=false
                s.run("flash",["confirmed":true,"digest":s.digest])
            }
        } message:{
            Text("\(s.port)\n\(s.edition.uppercased()) · \(s.imageBytes) B · \(s.digest.prefix(16))\n부트로더, 파티션 표와 앱을 기록하고 재부팅합니다.")
        }
    }
    var models:some View {
        VStack(alignment:.leading,spacing:16){
            VStack(alignment:.leading,spacing:14){
                Text("이 Mac의 A/B 저장소").font(.title3.bold())
                TextField("사용자 별칭",text:$s.writer).textFieldStyle(.roundedBorder)
                Picker("구간",selection:$s.kind){
                    Text("고정 구간 · G5M").tag("g5m");Text("연속 필기 · G5S").tag("g5s")
                }.pickerStyle(.segmented)
                Picker("출처",selection:$s.source){
                    Text("합성").tag("mock");Text("실측").tag("real")
                }.pickerStyle(.segmented)
                HStack{
                    Button("저장 상태 확인"){s.model("status")}.primary()
                    Button("모델 가져오기…"){s.openFile([s.kind]){installPath=$0;confirmModel=true}}
                    Button("정상본 내보내기…"){
                        let panel=NSSavePanel()
                        panel.nameFieldStringValue="restored."+s.kind
                        if panel.runModal() == .OK,let url=panel.url {s.model("export",url.path)}
                    }.disabled(s.bank.first==nil || s.bank.first=="none")
                }
            }.card()
            if s.kind=="g5s" {
                VStack(alignment:.leading,spacing:9){
                    Text("개인화 프로필 호환성").font(.headline)
                    Text("현재 별칭과 출처로 G5S 모델과 G5P 프로필을 순서대로 선택하세요. 저장소는 변경되지 않습니다.").muted()
                    Button("G5S · G5P 대조…"){
                        s.openFile(["g5s"]){model in
                            s.openFile(["g5p"]){profile in
                                s.run("profile",["file":model,"profile":profile,"writer":s.writer,"source":s.source])
                            }
                        }
                    }
                }.card()
            }
            if s.bank.count==4 {
                HStack{
                    metric("활성 공간",s.bank[0]=="none" ? "없음":s.bank[0],"검사 후 선택","square.stack.3d.up")
                    metric("세대",s.bank[1],s.bank[3]+" B","clock")
                    metric("손상 공간",["0":"없음","1":"A","2":"B","3":"A와 B"][s.bank[2]] ?? "확인 필요","무결성 검사","checkmark.shield")
                }
            }
            Text("사용자와 출처별로 모델을 나눕니다. 새 모델은 비활성 공간에 저장합니다. 두 모델이 있으면 이전 버전이 교체됩니다. 보드로 보내려면 정상본을 내보낸 뒤 USB 관리에서 선택하세요.").muted()
            Button("한글 학습실 열기"){
                let url=workspace.appendingPathComponent(".build/MyoGlyph Studio.app")
                if FileManager.default.fileExists(atPath:url.path) { NSWorkspace.shared.open(url) }
                else {s.error="먼저 ./scripts/trainer.sh로 학습실을 빌드하세요."}
            }
        }.disabled(s.busy)
        .onChange(of:[s.writer,s.kind,s.source]){_,_ in s.bank=[];s.message=""}
        .alert("선택한 저장소에 모델을 추가할까요?",isPresented:$confirmModel){
            Button("취소",role:.cancel){}
            Button("저장"){s.model("install",installPath)}
        } message:{ Text("\(s.writer) · \(s.kind) · \(s.source)\n\(URL(fileURLWithPath:installPath).lastPathComponent)\n저장소가 차 있으면 이전 버전을 교체합니다.") }
    }
    var body:some View {
        HStack(spacing:0){
            sidebar
            VStack(alignment:.leading,spacing:15){
                HStack{
                    Text(s.page.rawValue).font(.largeTitle.bold())
                    Spacer()
                    if s.busy && s.job != "scan" {
                        ProgressView().controlSize(.small)
                        Text(["flash":"설치 중 · 전원 유지","build":"빌드 중","diagnose":"진단 중","bank":"저장소 검사 중"][s.job] ?? "처리 중").muted()
                        if s.streaming {Button("중지"){s.stop()}}
                    }
                }
                if !s.error.isEmpty || !s.message.isEmpty {
                    HStack{
                        Text(s.error.isEmpty ? s.message:s.error).foregroundStyle(s.error.isEmpty ? jade:.red)
                        Spacer()
                        Button("닫기"){s.message="";s.error=""}.buttonStyle(.plain)
                    }.padding(10).background(.white,in:RoundedRectangle(cornerRadius:9))
                }
                ScrollView {
                    switch s.page {
                    case .home:home
                    case .link:USBView(s:s)
                    case .signal:signal
                    case .diagnosis:history
                    case .firmware:firmware
                    case .models:models
                    }
                }
            }.padding(25).background(paper)
        }.foregroundStyle(ink).tint(jade).preferredColorScheme(.light)
        .frame(minWidth:980,minHeight:715)
        .onReceive(Timer.publish(every:1,on:.main,in:.common).autoconnect()){date in
            now=date
            if !smoke && !s.virtual && !s.busy && !confirmFlash && !confirmModel && Int(date.timeIntervalSince1970)%5==0 {s.run("scan")}
        }
    }
}

@main struct Manager:App {
    @StateObject var store=Store()
    var body:some Scene {
        Window("MyoGlyph Manager",id:"manager"){
            Dashboard(s:store).environment(\.locale,Locale(identifier:"ko_KR"))
                .task {
                    store.reloadHistory()
                    store.switchDevice()
                    if smoke { await acceptance(store) }
                }
                .onDisappear {store.stop()}
                .onReceive(NotificationCenter.default.publisher(for:NSApplication.willTerminateNotification)){ _ in store.stop() }
        }.defaultSize(width:1080,height:780).windowResizability(.contentMinSize)
    }
}
