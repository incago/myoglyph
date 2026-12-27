import SwiftUI
import UniformTypeIdentifiers

struct HabitScore: Decodable {
    let total, base, personal, fixed, harmed, rejected: Int
    let prior: Int?
}
struct HabitReport: Decodable {
    let version, trained: Int
    let source, selected: String
    let validation, test: HabitScore
    let feedback: [String:Int]?
    let feedback_repaired: Int?
}
struct HabitRun: Decodable, Identifiable {
    let id, style: String
    let created: Double
    let durations: [String:Int]
    let report: HabitReport
    var decision: String {
        switch report.selected {
        case "candidate": return "새 판정 적용"
        case "previous": return "이전 판정 유지"
        default: return "기본 판정 유지"
        }
    }
}

struct HabitLab: View {
    @ObservedObject var store: Store
    @State private var style="fast"
    @State private var history=""
    @State private var writer=""
    @State private var files=[String:String]()
    @State private var confirmed=false
    @State private var resume=false
    @State private var preview=""
    private var usingFeedback: Bool { resume && files["feedback"] != nil }
    private var runs: [HabitRun] { store.habits.filter { $0.style==style } }
    private var current: HabitRun? { runs.first { $0.id==history } ?? runs.first }

    private func pick(_ key:String) {
        let panel=NSOpenPanel()
        panel.allowedContentTypes=[UTType(filenameExtension:key=="model" ? "g5s":"jsonl") ?? .data]
        if panel.runModal() == .OK, let file=panel.url {
            confirmed=false
            if key=="feedback" {
                files["train"]=nil
                files["feedback"]=nil
                do { preview=try feedbackPreview(file) }
                catch { store.error="웹에서 저장한 합성 자모 수정 JSONL 파일을 확인하세요."; return }
            }
            files[key]=file.path
        }
    }
    private func start() {
        var request:[String:Any]=["style":style]
        if resume, let current { request["previous"]=current.id }
        if usingFeedback {
            request["feedback"]=files["feedback"]
            request["confirmed"]=confirmed
        }
        if style=="files" {
            request["writer"]=writer
            request["confirmed"]=confirmed
            for (key,value) in files { request[key]=value }
        }
        store.run("habits",request)
    }
    private var inputs: some View {
        VStack(alignment:.leading,spacing:12) {
            Picker("학습 자료",selection:$style) {
                Text("빠른 필기").tag("fast")
                Text("보통 필기").tag("regular")
                Text("느린 필기").tag("slow")
                Text("세션 파일").tag("files")
            }.pickerStyle(.segmented)
            if resume, let current, current.report.source=="mock", current.report.selected != "base" {
                HStack {
                    Button("웹 수정 파일 선택") { pick("feedback") }
                    if usingFeedback {
                        Text(preview).captionStyle()
                        Button("제외") { files["feedback"]=nil; confirmed=false }
                    } else {
                        Text("같은 프로필로 확인한 오인식 자모만 재학습합니다.").captionStyle()
                    }
                }
            }
            if style=="files" {
                TextField("수집할 때 지정한 사용자 별칭",text:$writer).textFieldStyle(.roundedBorder)
                    .onChange(of:writer) { confirmed=false }
                Grid(alignment:.leading) {
                    ForEach(usingFeedback ? ["model","validate","test"] : ["model","train","validate","test"],id:\.self) { key in
                        GridRow {
                            Button(["model":"G5S 모델","train":"학습","validate":"검증","test":"평가"][key]!) { pick(key) }
                            Text(files[key].map { URL(fileURLWithPath:$0).lastPathComponent } ?? (key=="model" ? "연속 필기 모델":"서로 다른 JSONL 세션"))
                                .lineLimit(1).truncationMode(.middle).captionStyle()
                        }
                    }
                }
            } else if usingFeedback {
                Text("수정한 자모로만 학습하고 새 합성 신호로 검증 120개와 평가 480개를 진행합니다.").captionStyle()
            } else {
                Label("합성 예제  ·  24자모  ·  학습 120개 / 검증 120개 / 평가 480개",systemImage:"waveform").foregroundStyle(mintInk)
                Text("새로 시작하면 같은 예제를 재현합니다. 이어서 학습하면 다음 회차의 신호를 만듭니다.").captionStyle()
            }
            if usingFeedback || style=="files" {
                Toggle("사용자와 학습 자료의 자모 정답을 확인했습니다.",isOn:$confirmed)
            }
            HStack {
                if let current {
                    Toggle("아래 \(current.report.version)회차에서 이어서 학습",isOn:$resume)
                }
                Spacer()
                if store.busy { Text(store.progress.stage=="generating" ? "합성 세션 준비 중":"학습 및 검증 중").captionStyle() }
                ActionButton(title:usingFeedback ? "수정 자모 재학습" : (resume ? "이어서 학습":"새로 학습"),symbol:"play.fill",action:start)
                    .disabled((usingFeedback && !confirmed) || (style=="files" && (!confirmed || writer.isEmpty || files.count != 4)))
            }
        }.tile()
    }
    var body: some View {
        VStack(alignment:.leading,spacing:16) {
            inputs
            if let run=current {
                VStack(alignment:.leading,spacing:14) {
                    HStack {
                        Picker("저장 기록",selection:Binding(get:{run.id},set:{history=$0})) {
                            ForEach(runs) { item in
                                let stamp=Date(timeIntervalSince1970:item.created).formatted(date:.abbreviated,time:.standard)
                                Text("\(item.report.source=="mock" ? "합성":"실측") · \(item.report.version)회차 · \(stamp)").tag(item.id)
                            }
                        }
                        Spacer()
                        Button("저장 폴더 열기") {
                            let folder=store.dataRoot.appendingPathComponent("\(store.profile)/habits/\(run.id)")
                            let packed=folder.appendingPathComponent("profile.g5p")
                            NSWorkspace.shared.activateFileViewerSelecting([FileManager.default.fileExists(atPath:packed.path) ? packed : folder.appendingPathComponent("profile.g5h")])
                        }
                    }
                    if run.report.selected=="base" {
                        Text("기본 판정을 유지해 배포 파일을 만들지 않았습니다.").captionStyle()
                    } else if run.report.source=="mock" {
                        Text("웹·보드 합성 시험에는 저장 폴더의 profile.g5p를 사용하세요. 기존 기록은 G5H 변환이 필요합니다.").captionStyle()
                    } else {
                        Text("실측 프로필은 합성 시험에 사용할 수 없습니다.").captionStyle()
                    }
                    HabitResults(run:run)
                }.tile()
            } else {
                Text("학습 후 기본 모델과 개인 판정의 정답 수, 오교정, 자모별 동작 시간을 비교할 수 있습니다.")
                    .frame(maxWidth:.infinity,alignment:.leading).tile()
            }
        }.disabled(store.busy)
        .onChange(of:style) { history=""; resume=false; confirmed=false; files=[:] }
        .onChange(of:resume) { confirmed=false; files["feedback"]=nil }
        .onChange(of:history) { resume=false; confirmed=false }
        .onChange(of:store.habits.first?.id) { history=""; resume=false; confirmed=false; files=[:] }
    }
}

private struct HabitResults: View {
    let run: HabitRun
    var body: some View {
        let r=run.report, v=r.validation, t=r.test
        VStack(alignment:.leading,spacing:12) {
            HStack {
                Text(run.decision).font(.headline).foregroundStyle(mintInk)
                Text("누적 \(r.trained)개  ·  검증 정답  기존 \(v.prior ?? v.base) → 후보 \(v.personal) / \(v.total)").captionStyle()
            }
            Divider()
            if let pairs=r.feedback {
                Text("재학습한 수정  ·  "+pairSummary(pairs)).foregroundStyle(mintInk)
                if let repaired=r.feedback_repaired {
                    Text("선택한 판정으로 수정 표본을 다시 읽은 결과  \(repaired) / \(pairs.values.reduce(0,+))개 정답").captionStyle()
                }
            }
            Text("별도 평가  ·  \(t.total)개").font(.headline)
            comparison("기본 모델",t.base,t.total,muted)
            if let prior=t.prior { comparison("이전 판정",prior,t.total,muted) }
            comparison("선택된 판정",t.personal,t.total,mintInk)
            Text("교정 성공 \(t.fixed)개     오교정 \(t.harmed)개     인식 거부 \(t.rejected)개").captionStyle()
            Divider()
            Text("누적 표본의 자모별 평균 시간  ·  ms").font(.headline)
            LazyVGrid(columns:Array(repeating:GridItem(.flexible()),count:8)) {
                ForEach(alphabet,id:\.self) { ch in
                    if let ms=run.durations[ch] {
                        HStack { Text(ch).bold(); Text(String(ms)).monospacedDigit() }
                            .frame(maxWidth:.infinity).padding(.vertical,6).background(pale,in:RoundedRectangle(cornerRadius:6))
                    }
                }
            }
        }
    }
    func comparison(_ label:String,_ count:Int,_ total:Int,_ color:Color) -> some View {
        HStack {
            Text(label).frame(width:84,alignment:.leading)
            ProgressView(value:Double(count),total:Double(total)).tint(color)
            Text("\(count) / \(total)").monospacedDigit().frame(width:100,alignment:.trailing)
        }
    }
}

private func pairSummary(_ pairs:[String:Int]) -> String {
    pairs.keys.sorted().map { "\($0)  \(pairs[$0] ?? 0)개" }.joined(separator:"   ·   ")
}

func feedbackPreview(_ file:URL) throws -> String {
    struct Row: Decodable {
        let schema, source, prediction, label: String
        let confirmed: Bool
    }
    let handle=try FileHandle(forReadingFrom:file)
    defer { try? handle.close() }
    let limit=1024*1024
    guard let data=try handle.read(upToCount:limit+1), data.count<=limit else { throw CocoaError(.fileReadCorruptFile) }
    let lines=data.split(separator:10)
    guard (1...256).contains(lines.count) else { throw CocoaError(.fileReadCorruptFile) }
    var counts=[String:Int]()
    for line in lines {
        let row=try JSONDecoder().decode(Row.self,from:Data(line))
        guard row.schema=="glass5ide.feedback.1", row.source=="mock", row.confirmed,
              row.label != row.prediction, alphabet.contains(row.label), alphabet.contains(row.prediction)
        else { throw CocoaError(.fileReadCorruptFile) }
        counts[row.prediction+" → "+row.label,default:0]+=1
    }
    return pairSummary(counts)
}
