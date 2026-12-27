import SwiftUI
import UniformTypeIdentifiers

let alphabet = "ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ".map(String.init)
enum Page: String, CaseIterable {
    case studio = "신호 수집", history = "세션 기록", training = "모델 학습", models = "모델 보관함"
    case habits = "연속 필기 학습"
    var icon: String {
        switch self {
        case .habits: return "pencil.and.scribble"
        case .studio: return "waveform.path.ecg"
        case .history: return "rectangle.stack"
        case .training: return "cpu"
        case .models: return "shippingbox"
        }
    }
}
struct Profile: Decodable, Identifiable {
    let id, name: String
}
struct Session: Decodable, Identifiable {
    let id, name, source, labels: String
    let count: Int
    let created: Double
}
struct Metric: Decodable {
    let label: String
    let correct, total: Int
}
struct UnknownTest: Decodable {
    let accepted, total: Int
}
struct Report: Decodable {
    let unknown_test: UnknownTest?
    let gap_only_unknown_accepted, prototype_bytes, rejected_distance: Int?
    let train_windows, eval_windows, epochs, rejected_ties: Int
    let fp32_top1, int8_top1, int8_top3: Double
    let per_label: [Metric]
    // Existing CNN reports predate model comparison.
    let arch: String?
    let host_ns, min_gap, rejected_low, parameters, macs, scratch_bytes, training_examples: Int?
    let coverage, stress_top1, accepted_top1: Double?
    let augment: Bool?
}
struct Model: Decodable, Identifiable {
    let id, name, source: String
    let training, testing: [String]
    let created: Double
    let report: Report
    let validation: [String]?
    let pair: String?
}
struct Update: Decodable {
    let stage: String
    var arch, label, message, profile, selected: String?
    var total, done: Int?
    var loss, saved: Double?
    var demo: [String]?
    var wave: [[Int]]?
    var profiles: [Profile]?
    var sessions: [Session]?
    var habits: [HabitRun]?
    var models: [Model]?
}

@MainActor final class Store: ObservableObject {
    @Published var page = Page.studio
    @Published var profile = ""
    @Published var profiles = [Profile]()
    @Published var sessions = [Session]()
    @Published var habits = [HabitRun]()
    @Published var models = [Model]()
    @Published var sessionID = ""
    @Published var modelID = ""
    @Published var source = "mock"
    @Published var fast = true
    @Published var name = ""
    @Published var device = ""
    @Published var selected = Set(alphabet)
    @Published var repetitions = 3
    @Published var epochs = 60
    @Published var arch = "compare"
    @Published var augment = true
    @Published var minGap = 10
    @Published var index = 0
    @Published var roles = [String:Int]()
    @Published var job = ""
    @Published var error = ""
    @Published var notice = ""
    @Published var progress = Update(stage:"idle")
    @Published var preview: [[Int]]?
    @Published var latest: [[Int]]?
    @Published var sample = Update(stage:"idle")
    @Published var modelName = ""
    private var process: Process?
    private var cancelled = false
    private let root: URL
    private let testID: String?
    init(root: URL, testID: String? = nil) { self.root=root; self.testID=testID }
    var dataRoot: URL { root.appendingPathComponent(testID.map { ".build/"+$0 } ?? ".local/trainer") }
    var busy: Bool { !job.isEmpty }
    var labels: String { alphabet.filter { selected.contains($0) }.joined() }
    var current: Session? { sessions.first { $0.id == sessionID } }
    var result: Model? { models.first { $0.id == modelID } }
    func group(_ role: Int) -> [Session] { sessions.filter { roles[$0.id]==role } }
    var splitProblem: String? {
        let a=group(1), b=group(2), v=group(3)
        if a.isEmpty || b.isEmpty { return "학습과 평가에 서로 다른 세션을 지정하세요." }
        if Set((a+b+v).map(\.source)).count != 1 { return "합성 연습과 실측 기록을 분리하세요." }
        let x=Set(a.flatMap(\.labels)), y=Set(b.flatMap(\.labels))
        if !v.isEmpty {
            let z=Set(v.flatMap(\.labels))
            if x.count<2 || !x.isStrictSubset(of:y) || !x.isStrictSubset(of:z) {
                return "보정·평가에는 등록 자모 모두와 미등록 자모가 필요합니다."
            }
            return nil
        }
        if x != y || x.count < 2 { return "양쪽에 동일한 자모가 2개 이상 필요합니다." }
        return nil
    }

    func run(_ action: String, _ fields: [String:Any] = [:]) {
        guard !busy else { return }
        let worker = Process(), input = Pipe(), output = Pipe()
        worker.currentDirectoryURL = root
        worker.executableURL = root.appendingPathComponent(".venv/bin/python")
        worker.arguments = ["-I","-u","tools/trainer/worker.py"] + (testID.map { [$0] } ?? [])
        worker.standardInput=input
        worker.standardOutput=output
        worker.standardError=FileHandle.nullDevice
        var request=fields
        request["action"]=action
        if request["profile"] == nil { request["profile"]=profile }
        do {
            let payload=try JSONSerialization.data(withJSONObject:request)
            try worker.run()
            process=worker; job=action; cancelled=false; notice=""; error=""
            latest=nil
            progress=Update(stage:"starting")
            input.fileHandleForWriting.write(payload)
            input.fileHandleForWriting.closeFile()
        } catch {
            self.error="esp32 폴더에서 가상 환경을 준비한 뒤 앱을 다시 빌드하세요."
            return
        }
        DispatchQueue.global(qos:.userInitiated).async { [weak self] in
            let reader=output.fileHandleForReading
            var buffer=Data(), final: Update?
            while true {
                let chunk=reader.availableData
                if chunk.isEmpty { break }
                buffer.append(chunk)
                while let end=buffer.firstIndex(of:10) {
                    let line=buffer[..<end]
                    buffer.removeSubrange(...end)
                    guard let event=try? JSONDecoder().decode(Update.self,from:line) else { continue }
                    if ["library","sample","error"].contains(event.stage) { final=event }
                    else {
                        DispatchQueue.main.async { [weak self] in
                            self?.progress=event
                            if let wave=event.wave { self?.latest=wave }
                        }
                    }
                }
            }
            worker.waitUntilExit()
            let result=worker.terminationStatus==0 ? final : nil
            DispatchQueue.main.async { [weak self] in self?.complete(result) }
        }
    }
    private func complete(_ event: Update?) {
        let action=job
        job=""; process=nil
        if cancelled {
            cancelled=false; progress=Update(stage:"idle")
            run("library")
            notice="작업을 중지했습니다."
            return
        }
        guard let event else { error="작업을 완료하지 못했습니다. 가상 환경과 디스크 공간을 확인하세요."; return }
        if event.stage=="error" { error=event.message ?? "작업 실패"; return }
        if event.stage=="sample" { sample=event; return }
        if profile != event.profile {
            roles=[:]; sessionID=""; modelID=""; name=""; modelName=""; device=""
            sample=Update(stage:"idle"); progress=sample; page = .studio
        }
        habits=event.habits ?? []
        preview=event.wave
        profile=event.profile ?? ""
        profiles=event.profiles ?? []; sessions=event.sessions ?? []; models=event.models ?? []
        if result == nil { modelID=models.first?.id ?? "" }
        switch action {
        case "habits":
            notice="검증을 마치고 이 사용자에게 새 학습 기록을 저장했습니다."
        case "demo","challenge":
            guard let demo=event.demo, demo.count>=2 else { return }
            roles=[demo[0]:1,demo[1]:2]
            if demo.count==3 { roles[demo[2]]=3 }
            page = .training
            notice="서로 다른 합성 세션을 준비했습니다. 학습을 시작하세요."
        case "collect","import":
            name=""; page = .history
            if let id=event.selected { selectSession(id) }
        case "train":
            modelID=event.selected ?? ""; modelName=""; page = .models
        default: break
        }
    }
    func selectSession(_ id: String, _ position: Int = 0) {
        guard !busy else { return }
        sessionID=id; index=position; sample=Update(stage:"idle")
        run("sample",["id":id,"index":position])
    }
    func collect() {
        var fields: [String:Any]=["source":source,"fast":fast,"repeat":repetitions,"labels":labels,
                                  "name":name.isEmpty ? "수집 \(sessions.count+1)" : name]
        if source=="recorded" { fields["device"]=device }
        device=""
        run("collect", fields)
    }
    func train() {
        guard splitProblem == nil else { return }
        run("train",["arch":arch,"augment":augment,"min_gap":minGap,"calibrate":group(3).map(\.id),"train":group(1).map(\.id),"test":group(2).map(\.id),"epochs":epochs,
                     "name":modelName.isEmpty ? "한글 모델 \(models.count+1)" : modelName])
    }
    func stop() {
        if let worker=process, worker.isRunning { cancelled=true; worker.terminate() }
    }
    func importFile() {
        let panel=NSOpenPanel()
        panel.allowedContentTypes=[UTType(filenameExtension:"jsonl") ?? .data]
        panel.prompt="세션 가져오기"
        if panel.runModal() == .OK, let url=panel.url {
            run("import",["path":url.path,"name":String(url.deletingPathExtension().lastPathComponent.prefix(48))])
        }
    }
    func export(_ url: URL, portable: Bool = false) throws {
        guard let model=result else { throw CocoaError(.fileNoSuchFile) }
        let header=dataRoot.appendingPathComponent("\(profile)/models/\(model.id)/artifacts/").appendingPathComponent(portable ? "model.g5m" : "weights.hpp")
        try Data(contentsOf:header).write(to:url,options:.withoutOverwriting)
    }
    func saveModel(portable: Bool = false) {
        guard let model=result else { return }
        let panel=NSSavePanel()
        panel.nameFieldStringValue=portable ? "model.g5m" : "weights.hpp"
        panel.prompt="가중치 저장"
        panel.message=model.source=="mock" ? "합성 시험용 모델입니다. 기존 파일과 다른 위치를 선택하세요." : "개인 모델입니다. 로컬 폴더에 보관하세요."
        if panel.runModal() == .OK, let url=panel.url {
            do { try export(url, portable:portable); notice="가중치를 저장했습니다.  \(url.lastPathComponent)" }
            catch { self.error="저장할 수 없습니다. 기존 파일을 덮어쓰지 않도록 새 위치를 선택하세요." }
        }
    }
}
