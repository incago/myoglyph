import SwiftUI

let mintInk = Color(red:0.01,green:0.46,blue:0.37)
let ink = Color(red:0.10,green:0.15,blue:0.20)
let muted = Color(red:0.36,green:0.42,blue:0.49)
let lineColor = Color(red:0.87,green:0.90,blue:0.91)
let pale = Color(red:0.89,green:0.97,blue:0.94)
let ground = Color(red:0.955,green:0.965,blue:0.97)

extension View {
    func tile(_ pad: CGFloat = 20) -> some View {
        padding(pad).background(.white,in:RoundedRectangle(cornerRadius:15))
            .overlay(RoundedRectangle(cornerRadius:15).stroke(lineColor))
    }
    func captionStyle() -> some View {
        font(.system(size:12,weight:.medium)).foregroundStyle(muted)
    }
}
struct ActionButton: View {
    let title: String
    let symbol: String
    let action: ()->Void
    @Environment(\.isEnabled) private var enabled
    var body: some View {
        Button(action:action) {
            Label(title,systemImage:symbol).font(.system(size:14,weight:.semibold))
                .foregroundStyle(.white).padding(.horizontal,17).frame(height:38)
                .background(enabled ? mintInk : muted.opacity(0.5),in:RoundedRectangle(cornerRadius:10))
        }.buttonStyle(.plain)
    }
}
struct Badge: View {
    let source: String
    var body: some View {
        Text(source=="mock" ? "합성 연습" : "실측 기록").font(.system(size:11,weight:.semibold))
            .foregroundStyle(source=="mock" ? Color.indigo : mintInk)
            .padding(.horizontal,9).padding(.vertical,5)
            .background(source=="mock" ? Color.indigo.opacity(0.08) : pale,in:Capsule())
    }
}

struct Waveform: View {
    let wave: [[Int]]?
    let caption: String
    static let colors: [Color]=[mintInk,.blue,.purple,.orange,.cyan,.pink,.indigo,.teal]
    var body: some View {
        VStack(alignment:.leading,spacing:10) {
            HStack {
                Label("근전도 파형",systemImage:"waveform").font(.headline)
                Spacer()
                Text(caption).captionStyle()
            }
            Canvas { ctx,size in
                let strideY=size.height/8, width=size.width-46
                for col in 0...10 {
                    let x=40+CGFloat(col)*width/10
                    ctx.fill(Path(CGRect(x:x,y:0,width:1,height:size.height)),with:.color(ground))
                }
                let span=wave?.map { ($0.max() ?? 0)-($0.min() ?? 0) }.max() ?? 1
                for i in 0..<8 {
                    let y=strideY*(CGFloat(i)+0.5), color=Self.colors[i]
                    let label=Text(String(format:"CH %d",i+1)).font(.system(size:10,design:.monospaced)).foregroundColor(color)
                    ctx.draw(label,at:CGPoint(x:0,y:y),anchor:.leading)
                    ctx.fill(Path(CGRect(x:40,y:y,width:width,height:1)),with:.color(ground))
                    guard let wave, wave.count==8, !wave[i].isEmpty else { continue }
                    let points=wave[i]
                    let center=CGFloat(points.reduce(0,+))/CGFloat(points.count)
                    var path=Path()
                    for (j,v) in points.enumerated() {
                        let dx=CGFloat(j/2)/CGFloat(max(1,points.count/2-1))*width
                        let offset=(CGFloat(v)-center)/CGFloat(max(1,span))*strideY*0.86
                        let point=CGPoint(x:40+dx,y:y-offset)
                        if j%2==0 { path.move(to:point) } else { path.addLine(to:point) }
                    }
                    ctx.stroke(path,with:.color(color),lineWidth:1.55)
                }
            }.frame(minHeight:164).accessibilityLabel("8채널 근전도 파형")
            HStack { Text("2,048 Hz"); Spacer(); Text("500 ms  ·  8 CH") }
                .font(.system(size:11,design:.monospaced)).foregroundStyle(muted)
        }.tile()
    }
}

struct Studio: View {
    @ObservedObject var store: Store
    var recording: Bool { store.job=="collect" }
    var simulated: Bool { store.source=="mock" }
    var stage: String {
        switch store.progress.stage {
        case "prepare": return "준비하세요"
        case "write": return "지금 쓰세요"
        case "saved": return "기록 완료"
        default: return simulated ? "준비 중" : "밴드 확인 중"
        }
    }
    var target: some View {
        let count=store.selected.count*store.repetitions
        let label=recording ? store.progress.label : store.labels.first.map(String.init)
        return VStack(spacing:8) {
            HStack {
                Text(recording ? stage : "첫 자모").font(.system(size:14,weight:.semibold))
                Spacer()
                Circle().fill(recording ? Color.orange : Color.mint).frame(width:8,height:8)
            }
            Spacer(minLength:0)
            Text(label ?? "–").font(.system(size:88,weight:.medium)).foregroundStyle(.white)
                .frame(height:110)
            Spacer(minLength:0)
            ProgressView(value:Double(recording ? store.progress.done ?? 0 : 0),total:Double(max(count,1))).tint(.mint)
            HStack {
                Text("\(recording ? store.progress.done ?? 0 : 0) / \(count) 구간")
                Spacer(); Text(simulated ? "합성" : "실측")
            }.font(.system(size:12,weight:.medium)).monospacedDigit()
        }.foregroundStyle(Color(red:0.66,green:0.95,blue:0.87)).padding(20)
            .frame(width:209).background(LinearGradient(colors:[Color(red:0.06,green:0.27,blue:0.26),Color(red:0.06,green:0.15,blue:0.18)],startPoint:.topLeading,endPoint:.bottomTrailing),in:RoundedRectangle(cornerRadius:15))
    }
    var symbols: some View {
        VStack(alignment:.leading,spacing:13) {
            HStack {
                Text("연습할 자모").font(.headline)
                Text("\(store.selected.count) / 24").monospacedDigit().captionStyle()
                Spacer()
                ForEach(["전체","자음","모음","선택 해제"],id:\.self) { choice in
                    Button(choice) {
                        switch choice {
                        case "전체": store.selected=Set(alphabet)
                        case "자음": store.selected=Set(alphabet.prefix(14))
                        case "모음": store.selected=Set(alphabet.suffix(10))
                        default: store.selected=[]
                        }
                    }.buttonStyle(.plain).foregroundStyle(mintInk)
                }
            }
            LazyVGrid(columns:Array(repeating:GridItem(.flexible(),spacing:7),count:12),spacing:7) {
                ForEach(alphabet,id:\.self) { ch in
                    let checked=store.selected.contains(ch)
                    Button {
                        if checked { store.selected.remove(ch) } else { store.selected.insert(ch) }
                    } label: {
                        Text(ch).font(.system(size:18,weight:.medium))
                            .frame(maxWidth:.infinity,minHeight:37)
                            .foregroundStyle(checked ? mintInk : muted)
                            .background(checked ? pale : ground,in:RoundedRectangle(cornerRadius:8))
                            .overlay(RoundedRectangle(cornerRadius:8).stroke(recording && store.progress.label==ch ? mintInk : Color.clear,lineWidth:2))
                    }.buttonStyle(.plain).accessibilityValue(checked ? "선택" : "해제")
                }
            }
            Divider()
            HStack(spacing:16) {
                TextField("세션 이름 (선택)",text:$store.name).textFieldStyle(.roundedBorder)
                Stepper("자모당 \(store.repetitions)회",value:$store.repetitions,in:1...20).monospacedDigit().fixedSize()
            }
            if !simulated {
                SecureField("기존에 등록된 본인 밴드 UUID",text:$store.device).textFieldStyle(.roundedBorder)
                Text("준비 2초 · 쓰기 0.5초. 수집 시작 후 인증을 확인합니다. 등록 정보는 입력란에 남지 않습니다.").captionStyle()
            }
        }.tile().disabled(store.busy)
    }
    var body: some View {
        VStack(alignment:.leading,spacing:18) {
            HStack {
                Picker("수집 방식",selection:$store.source) {
                    Text("합성 연습").tag("mock"); Text("뉴럴밴드 실측").tag("recorded")
                }.labelsHidden().pickerStyle(.segmented).frame(width:232)
                if simulated {
                    Toggle("빠른 연습",isOn:$store.fast)
                        .help("해제하면 실측과 같은 준비 2초, 쓰기 0.5초로 연습합니다.")
                }
                Spacer()
                Button { store.importFile() } label:{ Label("세션 가져오기",systemImage:"square.and.arrow.down") }
            }.disabled(store.busy).onChange(of:store.source) { _,_ in store.device="" }
            HStack(spacing:16) {
                target
                Waveform(wave:recording ? store.latest : simulated ? store.preview : nil,
                         caption:recording ? (store.latest == nil ? "수집 대기" : "최근 구간") : simulated ? "합성 신호 예시" : "실측 대기")
            }.frame(height:258)
            symbols
            HStack {
                if recording {
                    Text("중지하면 이번 세션은 저장되지 않습니다.").captionStyle()
                    Spacer()
                    Button("수집 중지"){ store.stop() }.controlSize(.large)
                } else {
                    if simulated {
                        Button { store.run("demo") } label:{ Label("예제 세션 2개 만들기",systemImage:"sparkles") }
                            .help("자모 24개로 학습 72구간, 평가 24구간을 바로 만듭니다.")
                            .disabled(store.busy)
                        Button("미등록 자모 시험") { store.run("challenge") }
                            .help("학습·보정·평가 세션을 각각 만들어 잘못 받아들인 입력 수를 비교합니다.")
                            .disabled(store.busy)
                    } else {
                        Text("신뢰 확인 후 기존 등록으로만 연결합니다.").captionStyle()
                    }
                    Spacer()
                    ActionButton(title:simulated ? "합성 연습 시작" : "실측 수집 시작",symbol:"record.circle",action:store.collect)
                        .disabled(store.busy || store.selected.isEmpty || (!simulated && UUID(uuidString:store.device)==nil))
                }
            }
        }
    }
}
