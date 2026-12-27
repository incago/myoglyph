import SwiftUI

// Explicit test launch only. Uses a disposable profile under .build, no BLE.
@MainActor func acceptance(_ store: Store, _ root: URL) async {
    enum Failure: Error { case invalid }
    func check(_ condition:Bool,_ message:String) throws {
        if !condition { print("FAIL",message,store.error); throw Failure.invalid }
    }
    func wait() async throws {
        for _ in 0..<1200 {
            try await Task.sleep(nanoseconds:50_000_000)
            if !store.busy { try check(store.error.isEmpty,"worker"); return }
        }
        throw Failure.invalid
    }
    func snapshot(_ name:String) async throws {
        try await Task.sleep(nanoseconds:350_000_000)
        guard let view=NSApp.windows.first(where:{$0.isVisible && $0.contentView != nil && $0.frame.width>900})?.contentView,
              let image=view.bitmapImageRepForCachingDisplay(in:view.bounds) else { throw Failure.invalid }
        view.cacheDisplay(in:view.bounds,to:image)
        guard let data=image.representation(using:.png,properties:[:]) else { throw Failure.invalid }
        try data.write(to:root.appendingPathComponent(".build/Trainer-"+name+".png"))
    }
    do {
        try await wait()
        try check(store.profiles.count==1 && store.sessions.isEmpty,"new profile")
        try await snapshot("studio")
        store.selected=["ㅎ","ㅏ","ㄴ"]; store.repetitions=2; store.fast=false
        store.collect()
        try await Task.sleep(nanoseconds:500_000_000)
        store.stop()
        try await wait()
        try check(store.sessions.isEmpty,"cancel")
        store.fast=true
        store.collect()
        try await wait()
        try check(store.current?.count==6 && store.sample.wave?.count==8,"capture")
        store.selectSession(store.sessionID,2)
        try await wait()
        try check(store.sample.label==store.labels.map(String.init)[2],"sample")
        try await snapshot("session")
        let imported=store.dataRoot.appendingPathComponent("\(store.profile)/sessions/\(store.sessionID)/samples.jsonl")
        let saved=store.sample.saved
        store.run("import",["name":"가져온 예제","path":imported.path])
        try await wait()
        store.selectSession(store.sessionID,2)
        try await wait()
        try check(store.sample.saved==saved,"original timestamp")
        store.run("demo")
        try await wait()
        try check(store.splitProblem==nil && store.group(1).first?.count==72,"demo")
        try await snapshot("train")
        store.train()
        try await wait()
        try check(store.result?.report.eval_windows==24,"evaluation")
        try check(Set(store.models.compactMap { $0.report.arch })==["cnn","tcn"],"pair")
        try check(store.models.first?.pair != nil && store.models.first?.pair==store.models.last?.pair,"comparison")
        try check(store.result?.report.training_examples==216,"augmentation")
        try check(store.models.allSatisfy { ($0.report.host_ns ?? 0)>0 },"host timing")
        try await snapshot("model")
        let portable=store.dataRoot.appendingPathComponent("model.g5m")
        try store.export(portable,portable:true)
        let bytes=try Data(contentsOf:portable)
        try check(bytes.prefix(8)==Data([71,53,77,49,1,1,10,24]),"TCN portable")
        let url=store.dataRoot.appendingPathComponent("weights.hpp")
        try store.export(url)
        let text=try String(contentsOf:url,encoding:.utf8)
        try check(text.contains("bridge::TemporalWeights trained") && text.contains("true"),"export")
        store.page = .habits
        store.run("habits",["style":"fast"])
        try await wait()
        try check(store.habits.first?.report.trained==120,"first habit profile")
        store.run("habits",["style":"fast","previous":store.habits[0].id])
        try await wait()
        try check(store.habits.count==2 && store.habits[0].report.trained==240 &&
                  store.habits[0].durations.count==24 && store.habits[0].report.test.total==480,"continued learning")
        let packed=store.dataRoot.appendingPathComponent("\(store.profile)/habits/\(store.habits[0].id)/profile.g5p")
        let profileBytes=try Data(contentsOf:packed)
        try check(profileBytes.count==1660 && profileBytes.prefix(4)==Data("G5P1".utf8),"G5P export")
        try await snapshot("habits")
        let edits=root.appendingPathComponent(".build/feedback-smoke.jsonl")
        let preview=try feedbackPreview(edits)
        try check(preview.contains("→"),"reviewed correction preview")
        store.run("habits",["style":"fast","previous":store.habits[1].id,
                            "feedback":edits.path,"confirmed":true])
        try await wait()
        try check(store.habits.count==3 && store.habits[0].report.trained==121 &&
                  store.habits[0].report.feedback?.count==1,"reviewed correction training")
        try await snapshot("feedback")
        let first=store.profile
        store.run("create",["name":"두 번째 사용자"])
        try await wait()
        try check(store.sessions.isEmpty && store.models.isEmpty && store.habits.isEmpty,"separation")
        store.run("library",["profile":first])
        try await wait()
        try check(store.models.count==2 && store.sessions.count==4 && store.habits.count==3,"restore")
        store.run("challenge")
        try await wait()
        try check(store.group(3).first?.count==96 && store.splitProblem==nil,"calibration split")
        store.arch="tcn"
        store.train()
        try await wait()
        try check(store.result?.report.unknown_test?.total==48,"unknown labels")
        try await snapshot("calibration")
        print("PASS · Mac trainer, capture, preview, PyTorch, verified INT8 export, profile isolation")
        exit(0)
    } catch {
        print("FAIL · Trainer smoke test",error)
        exit(1)
    }
}
