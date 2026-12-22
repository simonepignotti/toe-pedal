// Connects every Bluetooth MIDI device this Mac knows that is switched on, says which, and quits.
// macOS remembers the devices from Audio MIDI Setup, but doesn't reconnect them all by itself.
//
// This does the same as the Connect button there: connect over Bluetooth, then ask macOS's Bluetooth MIDI driver
// to take the connection over. Both are needed: when the driver connects alone, macOS uses an address that a paired
// device may not recognise. Apple's documented request, MIDIBluetoothDriverActivateAllConnections(), did nothing on
// macOS 27.2, so this makes the button's request, which isn't documented and may change.
import CoreBluetooth
import CoreMIDI
import Foundation

let waitSeconds = 10.0
let midiService = CBUUID(string: "03B80E5A-EDE8-4B33-A751-6CE34EC4C700")

struct Device {
    let ref: MIDIDeviceRef
    let id: UUID
    let name: String
    var online: Bool {
        var offline: Int32 = 1
        MIDIObjectGetIntegerProperty(ref, kMIDIPropertyOffline, &offline)
        return offline == 0
    }
}

func text(_ object: MIDIObjectRef, _ property: String) -> String? {
    var value: Unmanaged<CFString>?
    guard MIDIObjectGetStringProperty(object, property as CFString, &value) == noErr else { return nil }
    return value?.takeRetainedValue() as String?
}

let allDevices = (0..<MIDIGetNumberOfDevices()).map(MIDIGetDevice)

// The driver's own device, which takes requests.
let driver = allDevices.first {
    var isDriver: Int32 = 0
    MIDIObjectGetIntegerProperty($0, "is BLE MIDI null device" as CFString, &isDriver)
    return isDriver == 1
}

// The MIDI devices that carry a Bluetooth ID.
let devices: [Device] = allDevices.filter { $0 != driver }.compactMap { ref in
    guard let id = text(ref, "BLE MIDI Device UUID").flatMap(UUID.init) else { return nil }
    return Device(ref: ref, id: id, name: text(ref, kMIDIPropertyName as String) ?? "Unnamed device")
}

func finish(_ message: String) -> Never {
    print(message)
    let show = Process()
    show.executableURL = URL(fileURLWithPath: "/usr/bin/osascript")
    show.arguments = ["-e", "on run argv", "-e", "display notification (item 1 of argv) with title \"Reconnect MIDI\"",
                      "-e", "end run", message]
    try? show.run()
    show.waitUntilExit()
    exit(0)
}

final class Reconnector: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    private var central: CBCentralManager!
    private var peripherals: [CBPeripheral] = []
    private let missing = devices.filter { !$0.online }

    func start() {
        if devices.isEmpty { finish("No known Bluetooth MIDI devices. Connect them once in Audio MIDI Setup.") }
        if missing.isEmpty { finish("Already connected: \(names(devices))") }
        central = CBCentralManager(delegate: self, queue: .main) // asks for permission the first time
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn:
            guard peripherals.isEmpty else { return }
            peripherals = central.retrievePeripherals(withIdentifiers: missing.map(\.id))
            peripherals.forEach { central.connect($0) }
            waitForDevices(until: Date() + waitSeconds)
        case .poweredOff:
            finish("Bluetooth is off.")
        case .unauthorized:
            finish("Allow Bluetooth for Reconnect MIDI in System Settings, Privacy & Security.")
        default:
            break // not known yet
        }
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        print("connected to \(peripheral.name ?? "?")")
        peripheral.delegate = self
        peripheral.discoverServices([midiService])
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let driver, let device = missing.first(where: { $0.id == peripheral.identifier }) else { return }
        let request = ["BLE MIDI Device UUID": device.id.uuidString, "name": device.name] as CFDictionary
        print("handing over: \(MIDIObjectSetDictionaryProperty(driver, "BLE MIDI Remote Peripheral" as CFString, request))")
    }

    private func waitForDevices(until end: Date) {
        let back = missing.filter(\.online)
        if back.count < missing.count && Date() < end {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.2) { self.waitForDevices(until: end) }
            return
        }
        // The MIDI system holds its own connection now; this only gives up ours, and the attempts that failed.
        peripherals.forEach { central.cancelPeripheralConnection($0) }
        finish(back.isEmpty ? "Not found: \(names(missing))" : "Connected: \(names(back))")
    }

    private func names(_ list: [Device]) -> String {
        list.map(\.name).joined(separator: ", ")
    }
}

setvbuf(stdout, nil, _IOLBF, 0)
let reconnector = Reconnector()
reconnector.start()
RunLoop.main.run()
