import SwiftUI

private func timestamp(_ time: Double) -> String {
    Date(timeIntervalSince1970:time).formatted(date:.abbreviated,time:.shortened)
}

struct History: View {
    @ObservedObject var store: Store
    var body: some View {
        VStack(alignment:.leading,spacing:18) {
            HStack {
                Text("저장된 세션 \(store.sessions.count)개").font(.headline)
                Spacer()
                Button("세션 가져오기",action:store.importFile)
                Button("모델 학습으로 이동") { store.page = .training }
            }
            VStack(spacing:12) {
                ForEach(store.sessions) { session in
                    if session.id != store.sessions.first?.id { Divider() }
                    Button { store.selectSession(session.id) } label:{
                        HStack(spacing:12) {
                            Image(systemName:session.id==store.sessionID ? "checkmark.circle.fill" : "circle")
                                .foregroundStyle(mintInk)
                            VStack(alignment:.leading,spacing:4) {
                                Text(session.name).font(.headline).lineLimit(1)
                                Text(timestamp(session.created)).captionStyle()
                            }
                            Spacer()
                            Badge(source:session.source)
                            Text("자모 \(Set(session.labels).count)개   ·   \(session.count)구간").captionStyle()
                        }.contentShape(Rectangle())
                    }.buttonStyle(.plain)
                }
            }.tile()
            if let current=store.current {
                HStack {
                    Text("구간별 파형").font(.headline)
                    Button("Finder에서 보기") {
                        let file=store.dataRoot.appendingPathComponent("\(store.profile)/sessions/\(current.id)/samples.jsonl")
                        NSWorkspace.shared.activateFileViewerSelecting([file])
                    }
                    if let saved=store.sample.saved { Text(timestamp(saved)).captionStyle() }
                    Spacer()
                    Button { store.selectSession(current.id,store.index-1) } label:{ Image(systemName:"chevron.left") }
                        .disabled(store.index==0)
                    Text("\(store.index+1) / \(current.count)").monospacedDigit()
                    Button { store.selectSession(current.id,store.index+1) } label:{ Image(systemName:"chevron.right") }
                        .disabled(store.index+1>=current.count)
                }
                HStack(spacing:14) {
                    VStack {
                        Text(store.sample.label ?? "…").font(.system(size:60))
                        Text("기록된 자모").captionStyle()
                    }.frame(width:105,height:210).tile()
                    Waveform(wave:store.sample.wave,caption:String(current.name.prefix(18))).frame(height:250)
                }
                LazyVGrid(columns:[GridItem(.adaptive(minimum:34),spacing:5)],spacing:5) {
                    ForEach(Array(current.labels.enumerated()),id:\.offset) { i,ch in
                        Button { store.selectSession(current.id,i) } label:{
                            Text(String(ch)).frame(maxWidth:.infinity,minHeight:31)
                                .foregroundStyle(i==store.index ? Color.white : ink)
                                .background(i==store.index ? mintInk : Color.white,in:RoundedRectangle(cornerRadius:6))
                        }.buttonStyle(.plain)
                    }
                }
            }
        }.disabled(store.busy)
    }
}

struct Training: View {
    @ObservedObject var store: Store
    var body: some View {
        VStack(alignment:.leading,spacing:18) {
            HStack(spacing:15) {
                ForEach(1...2,id:\.self) { n in
                    let group=store.group(n)
                    VStack(alignment:.leading,spacing:8) {
                        Label(n==1 ? "학습 데이터" : "평가 데이터",systemImage:n==1 ? "square.stack.3d.up":"checkmark.seal").foregroundStyle(mintInk)
                        HStack(alignment:.firstTextBaseline) {
                            Text("\(group.reduce(0){$0+$1.count})").font(.system(size:31,weight:.bold,design:.rounded))
                            Text("구간").captionStyle()
                            Spacer()
                            Text("세션 \(group.count)개  ·  자모 \(Set(group.flatMap(\.labels)).count)개").captionStyle()
                        }
                    }.tile()
                }
            }
            VStack(alignment:.leading,spacing:13) {
                HStack {
                    Text("세션 분리").font(.headline)
                    Spacer()
                    if store.group(3).isEmpty {
                        Text("미등록 입력을 시험하려면 별도 보정 세션을 지정하세요.").captionStyle()
                    } else {
                        Text("보정 \(store.group(3).reduce(0){$0+$1.count})구간  ·  평가 전 거부 기준을 결정합니다.").captionStyle()
                    }
                }
                ForEach(store.sessions) { s in
                    Divider()
                    HStack(spacing:12) {
                        VStack(alignment:.leading,spacing:3) {
                            Text(s.name).font(.headline).lineLimit(1)
                            Text("\(s.count)구간  ·  "+timestamp(s.created)).captionStyle()
                        }
                        Spacer()
                        Badge(source:s.source)
                        Picker(s.name,selection:Binding(get:{store.roles[s.id] ?? 0},set:{store.roles[s.id]=$0})) {
                            Text("제외").tag(0);Text("학습").tag(1);Text("보정").tag(3);Text("평가").tag(2)
                        }.labelsHidden().pickerStyle(.segmented).frame(width:225)
                    }
                }
            }.tile().disabled(store.busy)
            VStack(alignment:.leading,spacing:15) {
                HStack {
                    Picker("모델",selection:$store.arch) {
                        Text("CNN").tag("cnn")
                        Text("TCN").tag("tcn")
                        Text("둘 다 비교").tag("compare")
                    }.pickerStyle(.segmented).frame(width:320).disabled(store.busy)
                    Text("8채널  ·  500 ms  ·  INT8 변환  ·  C++ 검증").captionStyle()
                    Spacer()
                }
                HStack(spacing:20) {
                    Toggle("학습 데이터 증강",isOn:$store.augment)
                        .help("채널 혼합과 잡음을 적용한 두 사본을 추가합니다.")
                    Spacer()
                    Stepper("최소 점수 차이  \(store.minGap)%",value:$store.minGap,in:0...100,step:5)
                        .fixedSize().help("상위 두 점수의 상대 차이가 기준 미만이면 거부합니다. 확률이 아닙니다.")
                }.disabled(store.busy)
                HStack(spacing:20) {
                    TextField("모델 이름 (선택)",text:$store.modelName).textFieldStyle(.roundedBorder)
                    Stepper("학습 \(store.epochs)회",value:$store.epochs,in:5...300,step:5).fixedSize()
                }.disabled(store.busy)
                if store.job=="train" {
                    let e=store.progress
                    HStack {
                        if let arch=e.arch { Text(arch.uppercased()).bold() }
                        if e.stage=="verify" { Text("C++로 평가 구간을 대조하고 있습니다.") }
                        else if let loss=e.loss {
                            Text("학습 \(e.done ?? 0) / \(store.epochs)  ·  손실 "+String(format:"%.4f",loss))
                        } else { Text("PyTorch와 데이터를 준비하고 있습니다.") }
                        Spacer(); Button("중지",action:store.stop)
                    }
                    ProgressView(value:Double(e.stage=="verify" ? store.epochs : e.done ?? 0),total:Double(store.epochs))
                } else {
                    HStack {
                        Text(store.splitProblem ?? (store.group(1).first?.source=="mock" ?
                             "합성 결과는 실제 필기 정확도를 나타내지 않습니다." : "학습 전에 중복 파형을 확인합니다.")).captionStyle()
                        Spacer()
                        ActionButton(title:"학습 시작",symbol:"play.fill",action:store.train)
                            .disabled(store.splitProblem != nil || store.busy)
                    }
                }
            }.tile()
        }
    }
}

struct Models: View {
    @ObservedObject var store: Store
    var body: some View {
        if let model=store.result {
            let report=model.report
            VStack(alignment:.leading,spacing:18) {
                HStack {
                    Picker("모델",selection:$store.modelID) {
                        ForEach(store.models) { m in Text((m.report.arch ?? "cnn").uppercased()+"  ·  "+m.name+"  ·  "+timestamp(m.created)).tag(m.id) }
                    }.labelsHidden().frame(maxWidth:360)
                    Spacer(); Badge(source:model.source)
                }
                if report.arch != nil {
                    Comparison(store:store,model:model)
                }
                if let unknown=report.unknown_test {
                    VStack(alignment:.leading,spacing:8) {
                        Text("미등록 자모 오인식").font(.headline)
                        Text("점수 기준만 적용  \(report.gap_only_unknown_accepted ?? 0) / \(unknown.total)   →   최종 판정  \(unknown.accepted) / \(unknown.total)").font(.title3).bold().foregroundStyle(mintInk)
                        Text("대표 특징 \(report.prototype_bytes ?? 0) B  ·  거리 기준으로 \(report.rejected_distance ?? 0)구간 거부  ·  정답률은 등록 자모 기준").captionStyle()
                    }.frame(maxWidth:.infinity,alignment:.leading).tile()
                }
                HStack {
                    score("FP32  1순위",report.fp32_top1)
                    score("INT8  1순위",report.int8_top1)
                    score("INT8  상위 3개",report.int8_top3)
                }
                VStack(alignment:.leading,spacing:13) {
                    HStack {
                        Text("자모별 INT8 결과").font(.headline)
                        Spacer();Text("정답 / 평가 구간  ·  동점 \(report.rejected_ties)개  ·  점수 차이 미달 \(report.rejected_low ?? 0)개").captionStyle()
                    }
                    LazyVGrid(columns:Array(repeating:GridItem(.flexible()),count:6),spacing:9) {
                        ForEach(report.per_label,id:\.label) { row in
                            HStack {
                                Text(row.label).font(.system(size:17,weight:.semibold))
                                Spacer(); Text("\(row.correct)/\(row.total)").monospacedDigit()
                            }.padding(11).background(row.correct==row.total ? pale : Color.orange.opacity(0.14),in:RoundedRectangle(cornerRadius:8))
                        }
                    }
                    Divider()
                    Text("학습 \(report.train_windows)구간  ·  평가 \(report.eval_windows)구간  ·  \(report.epochs)회 학습").captionStyle()
                    if let ids=model.validation, !ids.isEmpty {
                        Text("보정  "+store.sessions.filter { ids.contains($0.id) }.map(\.name).joined(separator:", ")).captionStyle()
                    }
                    ForEach([1,2],id:\.self) { role in
                        let ids=role==1 ? model.training : model.testing
                        Text((role==1 ? "학습  " : "평가  ")+store.sessions.filter { ids.contains($0.id) }.map(\.name).joined(separator:", ")).captionStyle()
                    }
                }.tile()
                HStack {
                    VStack(alignment:.leading,spacing:7) {
                        Label("C++ 검증 완료  ·  \(report.eval_windows)구간 일치",systemImage:"checkmark.seal.fill").foregroundStyle(mintInk)
                        Text(model.source=="mock" ? "합성 모델은 시험 전용입니다. 실측 정확도를 나타내지 않습니다." : "기기별 실측 검증이 필요합니다.").captionStyle()
                    }
                    Spacer()
                    if report.arch != nil {
                        Button("시뮬레이터용 저장") { store.saveModel(portable:true) }
                    }
                    ActionButton(title:"ESP32 가중치 내보내기",symbol:"square.and.arrow.up") { store.saveModel() }
                }.tile()
            }
        }
    }
    func score(_ name: String,_ value: Double) -> some View {
        VStack(alignment:.leading,spacing:10) {
            Text(name).captionStyle()
            Text(value.formatted(.percent.precision(.fractionLength(1)))).font(.system(size:27,weight:.bold,design:.rounded))
            ProgressView(value:value)
        }.tile()
    }
}

private struct Comparison: View {
    @ObservedObject var store: Store
    let model: Model
    var entries: [Model] {
        guard let pair=model.pair else { return [model] }
        return store.models.filter { $0.pair==pair }.reversed()
    }
    func rate(_ value: Double?) -> String {
        value?.formatted(.percent.precision(.fractionLength(1))) ?? "–"
    }
    var body: some View {
        let r=model.report
        VStack(alignment:.leading,spacing:12) {
            HStack {
                Text(entries.count==2 ? "같은 세션에서 비교" : "모델 정보").font(.headline)
                Spacer()
                Text("증강 \(r.augment==true ? "켬" : "끔")  ·  학습 예시 \(r.training_examples ?? 0)개  ·  최소 점수 차이 \(r.min_gap ?? 0)%").captionStyle()
            }
            Grid(horizontalSpacing:12,verticalSpacing:9) {
                GridRow {
                    Text("모델"); Text("INT8 정답률"); Text("교란 시"); Text("채택률")
                    Text("가중치"); Text("계산 버퍼"); Text("곱셈 누산"); Text("Mac 추론")
                }.captionStyle()
                ForEach(entries) { m in
                    let stats=m.report
                    GridRow {
                        Button((stats.arch ?? "").uppercased()) { store.modelID=m.id }
                            .buttonStyle(.bordered).tint(model.id==m.id ? mintInk : muted)
                        Text(rate(stats.int8_top1)); Text(rate(stats.stress_top1)); Text(rate(stats.coverage))
                        Text("\(stats.parameters ?? 0) B"); Text("\(stats.scratch_bytes ?? 0) B"); Text("\(stats.macs ?? 0)회")
                        Text(stats.host_ns.map { String(format:"%.2f μs",Double($0)/1000) } ?? "–")
                            .help("Mac C++ 추론 반복 측정 중앙값입니다. ESP32 속도는 실측이 필요합니다.")
                    }.monospacedDigit()
                }
            }
            Text("채택한 구간의 정답률 \(rate(r.accepted_top1))  ·  교란 시험은 평가 특징에 채널 변화와 잡음을 더합니다.").captionStyle()
        }.tile()
    }
}
