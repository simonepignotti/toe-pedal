cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(toe_pedal)

target_sources(app PRIVATE
	src/main.c
	src/imu.c
	src/battery.c
	src/battery_gauge.c
	src/ble_midi.c
	src/ble_hosts.c
	src/host_table.c
	src/midi_out.c
	src/midi_rx.c
	src/params.c
	src/remote.c
	src/remote_proto.c
	src/config.c
	src/shell.c
	src/tilt.c
	src/usb_midi.c
	src/pedal_core.c
)
