import SwiftUI

/**
 * Settings view for app preferences
 */
struct SettingsView: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    
    var body: some View {
        TabView {
            GeneralSettingsView()
                .tabItem {
                    Label("General", systemImage: "gear")
                }
            
            VideoSettingsView()
                .tabItem {
                    Label("Video", systemImage: "tv")
                }
            
            AudioSettingsView()
                .tabItem {
                    Label("Audio", systemImage: "speaker.wave.2")
                }
            
            RecordingSettingsView()
                .tabItem {
                    Label("Recording", systemImage: "record.circle")
                }
        }
        .frame(width: 500, height: 350)
        .environmentObject(airplayManager)
    }
}

/**
 * General settings
 */
struct GeneralSettingsView: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    @AppStorage("startOnLogin") private var startOnLogin = false
    @AppStorage("startServerOnLaunch") private var startServerOnLaunch = true
    @AppStorage("showInMenuBar") private var showInMenuBar = true
    
    var body: some View {
        Form {
            Section {
                TextField("Server Name:", text: $airplayManager.serverName)
                    .textFieldStyle(.roundedBorder)
                    .help("This name will appear on iOS devices")
            } header: {
                Text("AirPlay Server")
            }
            
            Section {
                Toggle("Start at Login", isOn: $startOnLogin)
                Toggle("Start Server on Launch", isOn: $startServerOnLaunch)
                Toggle("Show in Menu Bar", isOn: $showInMenuBar)
            } header: {
                Text("Startup")
            }
            
            Section {
                Toggle("Enable Microphone Sharing", isOn: $airplayManager.micEnabled)
                    .help("Allow iOS devices to use your Mac's microphone")
            } header: {
                Text("Features")
            }
        }
        .formStyle(.grouped)
        .padding()
    }
}

/**
 * Video settings
 */
struct VideoSettingsView: View {
    @EnvironmentObject var airplayManager: AirPlayManager
    @AppStorage("preferHEVC") private var preferHEVC = true
    @AppStorage("hwAcceleration") private var hwAcceleration = true
    
    var body: some View {
        Form {
            Section {
                Picker("Maximum Resolution:", selection: $airplayManager.maxResolution) {
                    Text("1080p (1920×1080)").tag("1080p")
                    Text("1440p (2560×1440)").tag("1440p")
                    Text("4K (3840×2160)").tag("4k")
                }
                
                Picker("Maximum Frame Rate:", selection: $airplayManager.maxFps) {
                    Text("30 fps").tag(30)
                    Text("60 fps").tag(60)
                }
            } header: {
                Text("Quality")
            }
            
            Section {
                Toggle("Prefer HEVC (H.265)", isOn: $preferHEVC)
                    .help("HEVC provides better quality at lower bandwidth")
                Toggle("Hardware Acceleration", isOn: $hwAcceleration)
                    .help("Use VideoToolbox for GPU-accelerated decoding")
            } header: {
                Text("Codec")
            }
            
            Section {
                LabeledContent("Current Resolution:") {
                    Text("Not connected")
                        .foregroundColor(.secondary)
                }
                LabeledContent("Current Frame Rate:") {
                    Text("Not connected")
                        .foregroundColor(.secondary)
                }
            } header: {
                Text("Current Status")
            }
        }
        .formStyle(.grouped)
        .padding()
    }
}

/**
 * Audio settings
 */
struct AudioSettingsView: View {
    @AppStorage("audioOutput") private var audioOutput = "default"
    @AppStorage("audioVolume") private var audioVolume = 1.0
    @State private var audioDevices = ["Default Output", "MacBook Pro Speakers", "External Headphones"]
    
    var body: some View {
        Form {
            Section {
                Picker("Output Device:", selection: $audioOutput) {
                    ForEach(audioDevices, id: \.self) { device in
                        Text(device).tag(device)
                    }
                }
                
                LabeledContent("Volume:") {
                    HStack {
                        Image(systemName: "speaker.fill")
                            .foregroundColor(.secondary)
                        Slider(value: $audioVolume, in: 0...1)
                        Image(systemName: "speaker.wave.3.fill")
                            .foregroundColor(.secondary)
                    }
                }
            } header: {
                Text("Output")
            }
            
            Section {
                Picker("Input Device:", selection: .constant("default")) {
                    Text("Default Input").tag("default")
                    Text("MacBook Pro Microphone").tag("internal")
                }
                .disabled(true)
                .help("Microphone used when mic sharing is enabled")
            } header: {
                Text("Input (Microphone Sharing)")
            }
        }
        .formStyle(.grouped)
        .padding()
    }
}

/**
 * Recording settings
 */
struct RecordingSettingsView: View {
    @AppStorage("recordingFormat") private var recordingFormat = "mp4"
    @AppStorage("recordingQuality") private var recordingQuality = "high"
    @AppStorage("recordingPath") private var recordingPath = ""
    @AppStorage("includeAudio") private var includeAudio = true
    
    var body: some View {
        Form {
            Section {
                Picker("Format:", selection: $recordingFormat) {
                    Text("MP4 (H.264 + AAC)").tag("mp4")
                    Text("MOV (ProRes + PCM)").tag("mov")
                }
                
                Picker("Quality:", selection: $recordingQuality) {
                    Text("Low (5 Mbps)").tag("low")
                    Text("Medium (10 Mbps)").tag("medium")
                    Text("High (20 Mbps)").tag("high")
                    Text("Maximum (50 Mbps)").tag("max")
                }
                
                Toggle("Include Audio", isOn: $includeAudio)
            } header: {
                Text("Format")
            }
            
            Section {
                HStack {
                    TextField("Save recordings to:", text: $recordingPath)
                        .textFieldStyle(.roundedBorder)
                    
                    Button("Browse...") {
                        let panel = NSOpenPanel()
                        panel.canChooseFiles = false
                        panel.canChooseDirectories = true
                        panel.allowsMultipleSelection = false
                        
                        if panel.runModal() == .OK, let url = panel.url {
                            recordingPath = url.path
                        }
                    }
                }
            } header: {
                Text("Save Location")
            }
        }
        .formStyle(.grouped)
        .padding()
    }
}

#Preview {
    SettingsView()
        .environmentObject(AirPlayManager.shared)
}
