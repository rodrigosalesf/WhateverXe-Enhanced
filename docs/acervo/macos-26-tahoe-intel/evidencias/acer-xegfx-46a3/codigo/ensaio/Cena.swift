import SwiftUI

@MainActor final class Clock: ObservableObject {
    @Published var step = 0

}

struct TestScene: View {
    @ObservedObject var clock: Clock

    var body: some View {
        ZStack {
            stripes
            sampleCards
        }
    }

    private var stripes: some View {
        Canvas { context, size in
            let shift = CGFloat(clock.step % 144)
            for index in -2..<12 {
                let rect = CGRect(x: CGFloat(index * 144) + shift, y: 0, width: 48, height: size.height)
                let color: Color = index % 2 == 0 ? .cyan : .pink
                context.fill(Path(rect), with: .color(color))
            }
            for y in stride(from: CGFloat.zero, to: size.height, by: 28) {
                let line = CGRect(x: 0, y: y, width: size.width, height: 2)
                context.fill(Path(line), with: .color(.white))
            }
        }
        .background(LinearGradient(colors: [.black, .indigo, .orange], startPoint: .topLeading, endPoint: .bottomTrailing))
    }

    private var sampleCards: some View {
        VStack(spacing: 34) {
            HStack(spacing: 24) {
                Text("Liquid Glass").font(.title).frame(width: 270, height: 78)
                    .glassEffect(.regular, in: RoundedRectangle(cornerRadius: 25))
                Text("Vibrancy").font(.title).frame(width: 220, height: 78)
                    .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 25))
            }
            ZStack(alignment: .topLeading) {
                RoundedRectangle(cornerRadius: 18).fill(Color.red.opacity(0.42)).frame(width: 240, height: 125)
                RoundedRectangle(cornerRadius: 18).fill(Color.blue.opacity(0.46)).frame(width: 240, height: 125).offset(x: 140, y: 28)
            }.frame(width: 380, height: 160)
        }
    }
}
