import SwiftUI
import AVFoundation

/**
 * Main content view for displaying mirrored content
 */
struct ContentView: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    @State private var isHoveringControls = false
    
    var body: some View {
        ZStack {
            // Background
            Color.black
                .ignoresSafeArea()
            
            if airplayManager.isConnected {
                // Mirrored content view
                MirrorDisplayView()
                
                // Overlay controls (shown on hover)
                VStack {
                    Spacer()
                    ControlsOverlay()
                        .opacity(isHoveringControls ? 1 : 0)
                        .animation(.easeInOut(duration: 0.2), value: isHoveringControls)
                }
                .onHover { hovering in
                    isHoveringControls = hovering
                }
            } else {
                // Waiting for connection
                WaitingView()
            }
        }
        .frame(minWidth: 800, minHeight: 600)
    }
}

/**
 * View displayed when waiting for AirPlay connection
 */
struct WaitingView: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    @State private var pulseAnimation = false
    
    var body: some View {
        VStack(spacing: 30) {
            // Animated icon
            ZStack {
                Circle()
                    .fill(
                        LinearGradient(
                            colors: [Color.blue.opacity(0.3), Color.purple.opacity(0.3)],
                            startPoint: .topLeading,
                            endPoint: .bottomTrailing
                        )
                    )
                    .frame(width: 150, height: 150)
                    .scaleEffect(pulseAnimation ? 1.1 : 1.0)
                    .opacity(pulseAnimation ? 0.7 : 0.3)
                    .animation(.easeInOut(duration: 2).repeatForever(autoreverses: true), value: pulseAnimation)
                
                Image(systemName: "airplayaudio")
                    .font(.system(size: 60))
                    .foregroundStyle(
                        LinearGradient(
                            colors: [.blue, .purple],
                            startPoint: .topLeading,
                            endPoint: .bottomTrailing
                        )
                    )
            }
            .onAppear { pulseAnimation = true }
            
            VStack(spacing: 12) {
                Text(airplayManager.isRunning ? "Waiting for Connection" : "Server Not Running")
                    .font(.title)
                    .fontWeight(.semibold)
                    .foregroundColor(.white)
                
                Text(airplayManager.isRunning ? 
                     "Open Control Center on your iOS device and select \"\(airplayManager.serverName)\"" :
                     "Click Start to begin accepting connections")
                    .font(.body)
                    .foregroundColor(.gray)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal, 40)
            }
            
            if !airplayManager.isRunning {
                Button(action: { airplayManager.start() }) {
                    HStack {
                        Image(systemName: "play.fill")
                        Text("Start Server")
                    }
                    .font(.headline)
                    .foregroundColor(.white)
                    .padding(.horizontal, 30)
                    .padding(.vertical, 12)
                    .background(
                        LinearGradient(
                            colors: [.blue, .purple],
                            startPoint: .leading,
                            endPoint: .trailing
                        )
                    )
                    .cornerRadius(25)
                }
                .buttonStyle(.plain)
            } else {
                // Server status
                HStack(spacing: 8) {
                    Circle()
                        .fill(Color.green)
                        .frame(width: 8, height: 8)
                    Text("Server running as \"\(airplayManager.serverName)\"")
                        .font(.caption)
                        .foregroundColor(.gray)
                }
            }
        }
    }
}

/**
 * Mirror display view - shows the actual mirrored content
 */
struct MirrorDisplayView: View {
    var body: some View {
        GeometryReader { geometry in
            // Metal view would go here for GPU-accelerated rendering
            Rectangle()
                .fill(Color.black)
                .overlay(
                    Text("Mirrored Content")
                        .foregroundColor(.white.opacity(0.3))
                )
        }
    }
}

/**
 * Controls overlay shown on hover
 */
struct ControlsOverlay: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    @State private var showingRecordingPopup = false
    
    var body: some View {
        HStack(spacing: 20) {
            // Disconnect button
            Button(action: { airplayManager.stop() }) {
                Image(systemName: "xmark.circle.fill")
                    .font(.title2)
            }
            .buttonStyle(ControlButtonStyle(color: .red))
            .help("Disconnect")
            
            Spacer()
            
            // Device info
            VStack(spacing: 4) {
                Text(airplayManager.connectedDevice)
                    .font(.headline)
                    .foregroundColor(.white)
                
                if airplayManager.isRecording {
                    HStack {
                        Circle()
                            .fill(Color.red)
                            .frame(width: 8, height: 8)
                        Text(formatDuration(airplayManager.recordingDuration))
                            .font(.caption)
                            .foregroundColor(.red)
                    }
                }
            }
            
            Spacer()
            
            // Recording button
            Button(action: {
                if airplayManager.isRecording {
                    airplayManager.stopRecording()
                } else {
                    showingRecordingPopup = true
                }
            }) {
                Image(systemName: airplayManager.isRecording ? "stop.circle.fill" : "record.circle")
                    .font(.title2)
            }
            .buttonStyle(ControlButtonStyle(color: airplayManager.isRecording ? .red : .white))
            .help(airplayManager.isRecording ? "Stop Recording" : "Start Recording")
            .popover(isPresented: $showingRecordingPopup) {
                RecordingPopover()
            }
            
            // Screenshot button
            Button(action: { /* TODO: Take screenshot */ }) {
                Image(systemName: "camera.fill")
                    .font(.title2)
            }
            .buttonStyle(ControlButtonStyle(color: .white))
            .help("Take Screenshot")
        }
        .padding(.horizontal, 30)
        .padding(.vertical, 15)
        .background(
            RoundedRectangle(cornerRadius: 15)
                .fill(.ultraThinMaterial)
        )
        .padding()
    }
    
    func formatDuration(_ duration: TimeInterval) -> String {
        let minutes = Int(duration) / 60
        let seconds = Int(duration) % 60
        return String(format: "%02d:%02d", minutes, seconds)
    }
}

/**
 * Recording popover for setting recording options
 */
struct RecordingPopover: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    @State private var savePath = ""
    @State private var format = "mp4"
    @Environment(\.dismiss) var dismiss
    
    var body: some View {
        VStack(alignment: .leading, spacing: 15) {
            Text("Recording Settings")
                .font(.headline)
            
            Picker("Format:", selection: $format) {
                Text("MP4 (H.264)").tag("mp4")
                Text("MOV (ProRes)").tag("mov")
            }
            .pickerStyle(.segmented)
            
            HStack {
                Button("Cancel") {
                    dismiss()
                }
                
                Spacer()
                
                Button("Start Recording") {
                    let panel = NSSavePanel()
                    panel.allowedContentTypes = format == "mp4" ? [.mpeg4Movie] : [.quickTimeMovie]
                    panel.nameFieldStringValue = "AirPlay Recording.\(format)"
                    
                    if panel.runModal() == .OK, let url = panel.url {
                        airplayManager.startRecording(to: url.path)
                    }
                    dismiss()
                }
                .buttonStyle(.borderedProminent)
            }
        }
        .padding()
        .frame(width: 280)
    }
}

/**
 * Control button style
 */
struct ControlButtonStyle: ButtonStyle {
    let color: Color
    
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .foregroundColor(color)
            .padding(8)
            .background(
                Circle()
                    .fill(configuration.isPressed ? Color.white.opacity(0.2) : Color.clear)
            )
            .scaleEffect(configuration.isPressed ? 0.95 : 1.0)
    }
}

#Preview {
    ContentView()
        .environmentObject(AirPlayManager.shared)
}
