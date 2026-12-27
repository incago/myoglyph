import SwiftUI
@MainActor func acceptance(_ store:Store) async {
    enum Failure:Error {case invalid}
    func wait() async throws {
        for _ in 0..<600 {
            try await Task.sleep(nanoseconds:50_000_000)
            if !store.busy {
                if !store.error.isEmpty { throw Failure.invalid }
                return
            }
        }
        throw Failure.invalid
    }
    func capture(_ page:Page,_ name:String) async throws {
        store.page=page
        try await Task.sleep(nanoseconds:400_000_000)
        guard let view=NSApp.windows.first(where:{$0.isVisible && $0.frame.width>900})?.contentView,
              let image=view.bitmapImageRepForCachingDisplay(in:view.bounds) else {throw Failure.invalid}
        view.cacheDisplay(in:view.bounds,to:image)
        guard let png=image.representation(using:.png,properties:[:]) else {throw Failure.invalid}
        try png.write(to:workspace.appendingPathComponent(".build/Manager-"+name+".png"))
    }
    do {
        try await wait()
        guard store.readings["checks"]==127, !store.connected else {throw Failure.invalid}
        store.run("flash")
        guard !store.busy else {throw Failure.invalid}
        try await capture(.home,"home")
        store.link("info")
        try await wait()
        guard store.board["unlocked"]==1 else {throw Failure.invalid}
        store.level=80
        store.link("set",confirmed:true)
        try await wait()
        guard store.board["level"]==80 else {throw Failure.invalid}
        store.mode=3
        store.link("upload",file:workspace.appendingPathComponent(".build/fixture/model.g5s").path,confirmed:true)
        try await wait()
        guard store.board["slot"]==1, store.progress==100 else {throw Failure.invalid}
        store.mode=5
        store.link("upload",file:workspace.appendingPathComponent(".build/fixture/model.g5e").path,confirmed:true)
        try await wait()
        guard store.board["length"]==3126,store.progress==100 else {throw Failure.invalid}
        try await capture(.link,"usb")
        try await capture(.signal,"signal")
        store.run("diagnose")
        try await wait()
        guard store.page == .diagnosis, store.report?.report.checks.count==20 else {throw Failure.invalid}
        try await capture(.diagnosis,"report")
        try await capture(.firmware,"firmware")
        try await capture(.models,"models")
        print("PASS · six manager pages, USB settings and model, isolated demo, diagnostic history, no flash")
        exit(0)
    } catch {
        print("FAIL",error,store.error)
        exit(1)
    }
}
