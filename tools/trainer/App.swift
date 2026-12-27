import SwiftUI

private let workspace=URL(fileURLWithPath:Bundle.main.object(forInfoDictionaryKey:"TrainerWorkspace") as? String ?? FileManager.default.currentDirectoryPath)
private let smoke=CommandLine.arguments.contains("--smoke")

struct Dashboard: View {
    @ObservedObject var store: Store
    @State private var adding = false
    @State private var alias = ""
    var sidebar: some View {
        VStack(alignment:.leading,spacing:8) {
            HStack(spacing:10) {
                Image(systemName:"waveform").font(.system(size:20,weight:.semibold))
                    .foregroundStyle(Color.mint).frame(width:38,height:38)
                    .background(ink,in:RoundedRectangle(cornerRadius:11))
                VStack(alignment:.leading,spacing:2) {
                    Text("MyoGlyph").font(.system(size:18,weight:.bold))
                    Text("한글 학습실").captionStyle()
                }
            }.padding(.bottom,20)
            Text("사용자").captionStyle()
            HStack {
                Picker("사용자",selection:Binding(get:{store.profile},set:{ store.run("library",["profile":$0]) })) {
                    if store.profiles.isEmpty { Text("준비 중").tag("") }
                    ForEach(store.profiles) { p in Text(p.name).tag(p.id) }
                }.labelsHidden().frame(maxWidth:.infinity)
                Button { alias=""; adding=true } label:{ Image(systemName:"plus") }.help("프로필 추가")
            }.padding(.bottom,20)
            ForEach(Page.allCases,id:\.self) { page in
                Button {
                    store.notice=""; store.page=page
                    if page == .history, store.current==nil, let first=store.sessions.first { store.selectSession(first.id) }
                } label: {
                    HStack(spacing:9) {
                        Image(systemName:page.icon).frame(width:20)
                        Text(page.rawValue)
                        Spacer()
                        if page == .models || page == .history {
                            Text("\(page == .models ? store.models.count : store.sessions.count)").font(.caption.monospacedDigit())
                        }
                    }.font(.system(size:14,weight:store.page==page ? .semibold : .regular)).padding(11)
                        .background(store.page==page ? pale : Color.clear,in:RoundedRectangle(cornerRadius:9))
                        .foregroundStyle(store.page==page ? mintInk : ink).contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
            Spacer()
            Divider()
            Label("이 Mac에만 저장",systemImage:"lock.fill").captionStyle().padding(.top,8)
        }.padding(20).frame(width:212).background(Color.white).disabled(store.busy)
    }
    var body: some View {
        HStack(spacing:0) {
            sidebar
            Divider()
            ScrollView {
                VStack(alignment:.leading,spacing:18) {
                    HStack {
                        Text(store.page.rawValue).font(.system(size:26,weight:.bold))
                        Spacer()
                        if store.busy { ProgressView().controlSize(.small) }
                        Text("StickS3  /  한글 입력").captionStyle()
                    }
                    if !store.notice.isEmpty {
                        HStack {
                            Label(store.notice,systemImage:"checkmark.circle").foregroundStyle(mintInk)
                            Spacer()
                            Button { store.notice="" } label:{ Image(systemName:"xmark") }.buttonStyle(.plain)
                        }.padding(11).background(pale,in:RoundedRectangle(cornerRadius:9))
                    }
                    switch store.page {
                    case .habits: HabitLab(store:store).id(store.profile)
                    case .studio: Studio(store:store)
                    case .history where !store.sessions.isEmpty: History(store:store)
                    case .training where !store.sessions.isEmpty: Training(store:store)
                    case .models where !store.models.isEmpty: Models(store:store)
                    default:
                        VStack(spacing:18) {
                            Image(systemName:store.page.icon).font(.system(size:43)).foregroundStyle(mintInk)
                            Text(store.page == .models ? "아직 저장된 모델이 없습니다." : "먼저 연습 세션을 만들어 주세요.").font(.title3)
                            if !store.sessions.isEmpty {
                                Button("모델 학습으로 이동") { store.page = .training }
                            } else {
                                Text("기기 없이도 자모 24개의 합성 예제로 학습을 시험할 수 있습니다.").captionStyle()
                                ActionButton(title:"예제 세션 2개 만들기",symbol:"sparkles") { store.run("demo") }
                            }
                        }.frame(maxWidth:.infinity,minHeight:400).tile().disabled(store.busy)
                    }
                }.padding(26)
            }.background(ground)
        }.foregroundStyle(ink).tint(mintInk).preferredColorScheme(.light)
        .frame(minWidth:970,minHeight:690)
        .alert("새 사용자",isPresented:$adding) {
            TextField("프로필 이름",text:$alias)
            Button("취소",role:.cancel){}
            Button("만들기"){store.run("create",["name":alias])}
        } message:{ Text("세션과 모델은 사용자별로 나누어 저장합니다.") }
        .alert("작업을 확인하세요",isPresented:Binding(get:{ !store.error.isEmpty },set:{if !$0 {store.error=""}})) {
            Button("확인",role:.cancel) {}
        } message:{ Text(store.error) }
    }
}

@main struct TrainerApp: App {
    @StateObject private var store=Store(root:workspace,testID:smoke ? "test-"+UUID().uuidString.lowercased().replacingOccurrences(of:"-",with:"") : nil)
    var body: some Scene {
        Window("MyoGlyph Studio",id:"trainer") {
            Dashboard(store:store).environment(\.locale,Locale(identifier:"ko_KR"))
                .task {
                    store.run("library")
                    if smoke { await acceptance(store,workspace) }
                }
                .onDisappear { store.stop() }
                .onReceive(NotificationCenter.default.publisher(for:NSApplication.willTerminateNotification)){ _ in store.stop() }
        }.defaultSize(width:1080,height:758).windowResizability(.contentMinSize)
    }
}
