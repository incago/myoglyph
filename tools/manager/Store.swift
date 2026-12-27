import SwiftUI

let workspace = URL(fileURLWithPath: Bundle.main.object(forInfoDictionaryKey:"ManagerWorkspace") as? String ?? FileManager.default.currentDirectoryPath)
let smoke = CommandLine.arguments.contains("--smoke")
enum Page: String, CaseIterable {
    case home="장치 상태", link="USB 관리", signal="근전도", diagnosis="진단 이력", firmware="펌웨어", models="개인화 모델"
    var icon:String {
        switch self {
        case .home:return "rectangle.connected.to.line.below"
        case .link:return "cable.connector"
        case .signal:return "waveform.path.ecg"
        case .diagnosis:return "list.clipboard"
        case .firmware:return "cpu"
        case .models:return "square.stack.3d.up"
        }
    }
}
struct Event: Decodable {
    var message:String?, error:String?, origin:String?, report:String?, digest:String?, size:Int?
    var board:[String:Int]?, progress:Int?
    var ports:[String]?, readings:[String:Int]?, bank:[String]?, wave:[[Int]]?
}
struct Report: Decodable {
    let source:String, time:String, summary:String
    struct Check:Decodable { let name:String, state:String, detail:String }
    let checks:[Check]
}
struct Entry:Identifiable {
    let id:String, file:URL, report:Report
}
@MainActor final class Store:ObservableObject {
    @Published var page = Page.home
    @Published var virtual=true
    @Published var ports=[String]()
    @Published var port=""
    @Published var job=""
    @Published var message=""
    @Published var error=""
    @Published var readings=[String:Int]()
    @Published var updated=Date.distantPast
    @Published var wave=[[Int]]()
    @Published var origin=""
    @Published var device=""
    @Published var history=[Entry]()
    @Published var selected=""
    @Published var diagnostic=false
    @Published var digest=""
    @Published var imageBytes=0
    @Published var writer="demo"
    @Published var kind="g5m"
    @Published var source="mock"
    @Published var bank=[String]()
    @Published var board=[String:Int]()
    @Published var mode=1
    @Published var level=65
    @Published var seconds=30
    @Published var progress=0
    @Published var events=[String]()
    func clearBoard(){
        board=[:]; events=[]; progress=0; mode=1
        level=65; seconds=30
    }
    func log(_ text:String){
        events.insert(Date().formatted(date:.omitted,time:.standard)+"   "+text,at:0)
        if events.count>40 { events.removeLast() }
    }
    func link(_ op:String,file:String="",confirmed:Bool=false){
        run("link",["op":op,"file":file,"mode":mode,"level":level,"seconds":seconds,"confirmed":confirmed])
    }
    private var process:Process?
    private var stopping=false
    var busy:Bool { !job.isEmpty }
    var streaming:Bool { ["usb","live","replay"].contains(job) }
    var report:Entry? { history.first { $0.id==selected } ?? history.first }
    var connected:Bool { !port.isEmpty && ports.contains(port) }
    func reloadHistory(){
        let dir=workspace.appendingPathComponent(smoke ? ".build/manager-test":".local/doctor")
        let entries=(try? FileManager.default.contentsOfDirectory(at:dir,includingPropertiesForKeys:nil)) ?? []
        history=entries.sorted{$0.lastPathComponent>$1.lastPathComponent}.prefix(100).compactMap { dir -> Entry? in
            let file=dir.appendingPathComponent("report.json")
            guard let data=try? Data(contentsOf:file),let r=try? JSONDecoder().decode(Report.self,from:data) else { return nil }
            return Entry(id:dir.lastPathComponent,file:file,report:r)
        }
        if let r=report { selected=r.id }
    }
    func switchDevice(){
        clearBoard()
        readings=[:]; updated = .distantPast; wave=[]; origin=""; device=""; port=""; ports=[]
        digest=""; error=""; message=""
        if virtual { run("demo") } else { run("scan") }
    }
    func accept(_ event:Event){
        if let values=event.ports {
            if job=="scan" && error.hasPrefix("USB 탐색") {error=""}
            ports=values
            if !values.contains(port) {
                readings=[:]; updated = .distantPast
                port=values.count==1 ? values[0] : ""
            }
        }
        if let values=event.readings {
            readings=values; updated=Date()
            if job=="usb" || job=="link" {
                log("가동 \((values["ms"] ?? 0)/1000)초 · 내부 힙 \((values["heap"] ?? 0)/1024) KB · 오류 \(values["errors"] ?? 0)")
            }
        }
        if let values=event.board {
            board=values; level=values["level"] ?? 65; seconds=values["seconds"] ?? 30
        }
        if let n=event.progress {progress=n}
        if job=="link", let line=event.message ?? event.error {log(line)}
        if let samples=event.wave { wave=samples; origin=event.origin ?? "" }
        if let id=event.report { selected=id; reloadHistory(); page = .diagnosis }
        if let hash=event.digest { digest=hash; imageBytes=event.size ?? 0 }
        if let values=event.bank { bank=values }
        if let text=event.message { message=text }
        if let text=event.error {
            if job=="scan" { ports=[];port="";readings=[:];error="USB 탐색 실패 · ESP-IDF Python 환경을 확인하세요." }
            else {error=text}
        }
    }
    func run(_ action:String,_ extra:[String:Any]=[:]){
        guard !busy else {return}
        if virtual && ["live","usb","flash","scan"].contains(action) {return}
        var request:[String:Any]=["action":action,"port":port,"diagnostic":diagnostic,"virtual":virtual]
        for (k,v) in extra { request[k]=v }
        let idf=workspace.appendingPathComponent(".tools/idf/python_env/idf5.5_py3.12_env/bin/python")
        let local=workspace.appendingPathComponent(".venv/bin/python")
        let python=["scan","usb","flash","diagnose","link"].contains(action) && FileManager.default.isExecutableFile(atPath:idf.path) ? idf : local
        let worker=Process(), input=Pipe(), output=Pipe()
        worker.executableURL=FileManager.default.isExecutableFile(atPath:python.path) ? python : URL(fileURLWithPath:"/usr/bin/python3")
        worker.arguments=["tools/manager/worker.py"]+(smoke ? ["--smoke"]:[])
        worker.currentDirectoryURL=workspace
        var env=ProcessInfo.processInfo.environment
        env["PATH"]="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
        env["PYTHONUTF8"]="1"
        worker.environment=env
        worker.standardInput=input; worker.standardOutput=output; worker.standardError=FileHandle.nullDevice
        guard let data=try? JSONSerialization.data(withJSONObject:request) else {return}
        if action != "scan" { message=""; error="" }
        if ["inspect","build"].contains(action) { digest="" }
        if action=="link" {board=[:];progress=0}
        if action=="flash" {clearBoard()}
        if action=="bank" {bank=[]}
        if ["live","replay"].contains(action) {wave=[];origin=""}
        if action=="usb" {readings=[:];updated = .distantPast}
        do { try worker.run() } catch { self.error="작업 도구를 실행하지 못했습니다."; return }
        process=worker; job=action; stopping=false
        input.fileHandleForWriting.write(data)
        input.fileHandleForWriting.closeFile()
        Task.detached { [weak self] in
            var pending=Data()
            while true {
                let chunk=output.fileHandleForReading.availableData
                if chunk.isEmpty {break}
                pending.append(chunk)
                while let end=pending.firstIndex(of:10) {
                    if let event=try? JSONDecoder().decode(Event.self,from:pending[..<end]) {
                        await self?.accept(event)
                    }
                    pending.removeSubrange(...end)
                }
            }
            worker.waitUntilExit()
            await self?.finished(worker.terminationStatus)
        }
    }
    func finished(_ code:Int32){
        if stopping { error=""; message="수신 중지" }
        else if code != 0 && error.isEmpty {error="작업이 중단되었습니다."}
        else if streaming && error.isEmpty {message="수신 종료 · 마지막 데이터 표시 중"}
        if job=="flash" { readings=[:]; digest="" }
        if job=="live" { device="" }
        process=nil; job=""; stopping=false
    }
    func stop(){
        if streaming && process?.isRunning==true {stopping=true;process?.terminate()}
    }
    func model(_ op:String,_ path:String=""){
        run("bank",["op":op,"file":path,"writer":writer,"kind":kind,"source":source])
    }
    func openFile(_ extensions:[String],_ completion:(String)->Void){
        let panel=NSOpenPanel()
        panel.canChooseDirectories=false
        panel.allowsMultipleSelection=false
        if panel.runModal() == .OK,let url=panel.url {
            guard extensions.contains(url.pathExtension.lowercased()) else {
                error="."+extensions.joined(separator:", .")+" 파일을 선택하세요."
                return
            }
            completion(url.path)
        }
    }
}
