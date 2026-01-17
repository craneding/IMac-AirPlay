import SwiftUI

/**
 * iMac-AirPlay macOS Application
 * 
 * A native SwiftUI application for AirPlay receiving on macOS.
 */
@main
struct IMacAirPlayApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) var appDelegate
    @StateObject private var airplayManager = AirPlayManager.shared
    
    var body: some Scene {
        WindowGroup {
            ContentView()
                .environmentObject(airplayManager)
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentSize)
        
        Settings {
            SettingsView()
                .environmentObject(airplayManager)
        }
    }
}

/**
 * App Delegate for menu bar integration
 */
class AppDelegate: NSObject, NSApplicationDelegate {
    var statusItem: NSStatusItem?
    var popover: NSPopover?
    
    func applicationDidFinishLaunching(_ notification: Notification) {
        setupMenuBar()
    }
    
    func setupMenuBar() {
        statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        
        if let button = statusItem?.button {
            button.image = NSImage(systemSymbolName: "airplayaudio", accessibilityDescription: "iMac-AirPlay")
            button.action = #selector(togglePopover)
        }
        
        // Build menu
        let menu = NSMenu()
        menu.addItem(NSMenuItem(title: "Open iMac-AirPlay", action: #selector(openMainWindow), keyEquivalent: "o"))
        menu.addItem(NSMenuItem.separator())
        menu.addItem(NSMenuItem(title: "Start Server", action: #selector(startServer), keyEquivalent: "s"))
        menu.addItem(NSMenuItem(title: "Stop Server", action: #selector(stopServer), keyEquivalent: ""))
        menu.addItem(NSMenuItem.separator())
        menu.addItem(NSMenuItem(title: "Preferences...", action: #selector(openPreferences), keyEquivalent: ","))
        menu.addItem(NSMenuItem.separator())
        menu.addItem(NSMenuItem(title: "Quit", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q"))
        
        statusItem?.menu = menu
    }
    
    @objc func togglePopover() {
        if let window = NSApplication.shared.windows.first {
            if window.isVisible {
                window.orderOut(nil)
            } else {
                window.makeKeyAndOrderFront(nil)
                NSApplication.shared.activate(ignoringOtherApps: true)
            }
        }
    }
    
    @objc func openMainWindow() {
        if let window = NSApplication.shared.windows.first {
            window.makeKeyAndOrderFront(nil)
            NSApplication.shared.activate(ignoringOtherApps: true)
        }
    }
    
    @objc func startServer() {
        AirPlayManager.shared.start()
    }
    
    @objc func stopServer() {
        AirPlayManager.shared.stop()
    }
    
    @objc func openPreferences() {
        NSApp.sendAction(Selector(("showPreferencesWindow:")), to: nil, from: nil)
    }
}

/**
 * AirPlay Manager - Bridge to C++ core
 */
class AirPlayManager: ObservableObject {
    static let shared = AirPlayManager()
    
    @Published var isRunning = false
    @Published var isConnected = false
    @Published var connectedDevice = ""
    @Published var isRecording = false
    @Published var recordingDuration: TimeInterval = 0
    
    @Published var serverName = Host.current().localizedName ?? "iMac-AirPlay"
    @Published var maxResolution = "4k"
    @Published var maxFps = 60
    @Published var micEnabled = false
    
    private init() {}
    
    func start() {
        // TODO: Call C++ AirPlayServer::start() via bridge
        isRunning = true
        print("AirPlay server started")
    }
    
    func stop() {
        // TODO: Call C++ AirPlayServer::stop() via bridge
        isRunning = false
        isConnected = false
        print("AirPlay server stopped")
    }
    
    func startRecording(to path: String) {
        // TODO: Call C++ AirPlayServer::startRecording() via bridge
        isRecording = true
    }
    
    func stopRecording() {
        // TODO: Call C++ AirPlayServer::stopRecording() via bridge
        isRecording = false
        recordingDuration = 0
    }
}
