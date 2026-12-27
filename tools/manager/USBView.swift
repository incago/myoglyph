import SwiftUI

struct USBView:View {
    @ObservedObject var s:Store
    @State private var file=""
    var evaluating:Bool {file.lowercased().hasSuffix(".jsonl")}
    @State private var target=""
    @State private var confirm=false
    var destination:String {s.virtual ? "가상 장치":s.port}
    var locked:Bool {s.board["unlocked"] != 1}
    var slot:String {
        switch s.board["slot"] {
        case 1:return "A"
        case 2:return "B"
        case 0:return "비어 있음"
        default:return "조회 전"
        }
    }
    func ask(_ path:String){
        target=destination
        file=path
        confirm=true
    }
    var settings:some View {
        VStack(alignment:.leading,spacing:14){
            Label("화면 설정",systemImage:"sun.max").font(.headline)
            Stepper("밝기   \(s.level)",value:$s.level,in:25...120)
            Stepper("자동 꺼짐   \(s.seconds)초",value:$s.seconds,in:15...120)
            Text("설정 시간의 절반이 지나면 화면이 어두워집니다.").muted()
            Spacer()
            Button("설정 저장"){ask("")}.disabled(locked)
        }.card()
    }
    var models:some View {
        VStack(alignment:.leading,spacing:11){
            Label("장치 모델",systemImage:"internaldrive").font(.headline)
            Picker("저장 영역",selection:$s.mode){
                Text("고정 G5M · 합성").tag(1)
                Text("연속 G5S · 합성").tag(3)
                Text("영문·숫자·기호 G5E · 합성").tag(5)
                if !s.virtual {
                    Text("영문·숫자·기호 G5E · 실측").tag(4)
                    Text("고정 G5M · 실측").tag(0)
                    Text("연속 G5S · 실측").tag(2)
                }
            }.onChange(of:s.mode){_,_ in s.board=[:];s.progress=0}
            Text("활성 슬롯   "+slot).fontWeight(.medium)
            if let n=s.board["generation"] {
                Text("세대 \(n)   ·   \(s.board["length"] ?? 0) B").monospacedDigit()
                if let mask=s.board["damage"],mask>0 {
                    Text("손상 슬롯 "+(mask==3 ? "A, B":mask==1 ? "A":"B")).foregroundStyle(.red)
                }
            }
            Spacer()
            Button("모델 선택 및 전송…"){s.openFile([s.mode>=4 ? "g5e":s.mode>=2 ? "g5s":"g5m"]){ask($0)}}.disabled(locked)
            Button("정답 기록으로 인식 검사…"){s.openFile(["jsonl"]){ask($0)}}
                .disabled(locked || (s.board["slot"] ?? 0)==0)
            if s.progress>0 {
                ProgressView(value:Double(s.progress),total:100)
            }
        }.card()
    }
    var body:some View {
        VStack(alignment:.leading,spacing:15){
            HStack {
                VStack(alignment:.leading,spacing:7){
                    Text(destination.isEmpty ? "USB 포트를 선택하세요":destination).font(.headline)
                    Text(s.virtual ? "합성 전용 · 이 Mac에 저장됩니다.":"쓰기 허용은 Debug 화면에서 A를 길게 누른 후 60초간 유지됩니다.").muted()
                    if !s.board.isEmpty {
                        Text((locked ? "조회 시 잠김":"조회 시 쓰기 허용")+(s.virtual ? "":"   ·   NVS 가용 항목 \(s.board["entries"] ?? 0)개")).foregroundStyle(jade)
                    }
                }
                Spacer()
                Button("상태 조회"){s.link("info")}.primary().disabled(!s.virtual && !s.connected)
            }.card()
            HStack(alignment:.top,spacing:15){settings;models}.fixedSize(horizontal:false,vertical:true)
            VStack(alignment:.leading,spacing:10){
                HStack {
                    Text("최근 통신 기록").font(.headline)
                    Spacer()
                    if !s.virtual {Button("30초 상태 수신"){s.run("usb")}.disabled(!s.connected)}
                    Button("비우기"){s.events=[]}.disabled(s.events.isEmpty)
                }
                if s.events.isEmpty {Text("상태를 조회하면 결과가 여기에 표시됩니다.").muted()}
                ForEach(Array(s.events.enumerated()),id:\.offset){_,line in
                    Text(line).font(.callout.monospacedDigit())
                }
            }.card()
        }.disabled(s.busy)
        .alert(evaluating ? "복구를 허용하고 검사할까요?":file.isEmpty ? "화면 설정을 저장할까요?":"장치의 모델을 교체할까요?",isPresented:$confirm){
            Button("취소",role:.cancel){}
            Button(evaluating ? "검사":"저장"){
                if target==destination && !s.busy {
                    s.link(evaluating ? "evaluate":file.isEmpty ? "set":"upload",file:file,confirmed:true)
                } else {s.error="대상을 다시 조회하세요."}
            }
        } message:{
            Text(target+"\n"+(evaluating ?
                URL(fileURLWithPath:file).lastPathComponent+"\n정답이 있는 같은 사용자의 기록 1~64건을 선택하세요. 특징과 정답을 장치에 보냅니다. 이전 모델만 맞힌 서로 다른 오류가 3회 연속이면 현재 모델을 격리합니다.":file.isEmpty ? "밝기 \(s.level) · 자동 꺼짐 \(s.seconds)초":
                URL(fileURLWithPath:file).lastPathComponent+"\n선택 영역의 이전 백업이 교체될 수 있습니다. 실시간 입력은 켜지지 않습니다."))
        }
    }
}
