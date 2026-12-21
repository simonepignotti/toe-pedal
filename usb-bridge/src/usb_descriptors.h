/*
 * Based on free-dap's platform/samd11/usb_descriptors.h, Copyright (c) 2019-2022 Alex Taradov, BSD-3-Clause.
 *
 * One USB device with three functions: MIDI, the serial console, and the CMSIS-DAP v2 debugger.
 */
#ifndef USB_DESCRIPTORS_H
#define USB_DESCRIPTORS_H

#include "usb_std.h"
#include "usb_cdc.h"
#include "usb_winusb.h"

#define USB_ENABLE_BOS
#define USB_BCD_VERSION 0x0210

enum {
	USB_STR_ZERO,
	USB_STR_MANUFACTURER,
	USB_STR_PRODUCT,
	USB_STR_SERIAL_NUMBER,
	USB_STR_CONSOLE,
	USB_STR_DAP, /* OpenOCD finds the debugger by "CMSIS-DAP" in this one */
	USB_STR_COUNT,
};

enum {
	USB_MIDI_EP_SEND = 1,
	USB_MIDI_EP_RECV = 2,
	USB_BULK_EP_RECV = 3,
	USB_BULK_EP_SEND = 4,
	USB_CDC_EP_COMM = 5,
	USB_CDC_EP_SEND = 6,
	USB_CDC_EP_RECV = 7,
};

/* The console is interface 2 as in Seeed's firmware, which keeps its /dev/cu.usbmodem name on a Mac. */
enum {
	USB_INTF_AUDIO,
	USB_INTF_MIDI,
	USB_INTF_CDC_COMM,
	USB_INTF_CDC_DATA,
	USB_INTF_BULK,
	USB_INTF_COUNT,
};

/* USB Audio 1.0 and USB MIDI 1.0 descriptors */
typedef struct USB_PACK {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint16_t bcdADC;
	uint16_t wTotalLength;
	uint8_t bInCollection;
	uint8_t baInterfaceNr;
} usb_audio_header_descriptor_t;

typedef struct USB_PACK {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint16_t bcdMSC;
	uint16_t wTotalLength;
} usb_midi_header_descriptor_t;

typedef struct USB_PACK {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint8_t bJackType;
	uint8_t bJackID;
	uint8_t iJack;
} usb_midi_in_jack_descriptor_t;

typedef struct USB_PACK {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint8_t bJackType;
	uint8_t bJackID;
	uint8_t bNrInputPins;
	uint8_t baSourceID;
	uint8_t baSourcePin;
	uint8_t iJack;
} usb_midi_out_jack_descriptor_t;

typedef struct USB_PACK {
	usb_endpoint_descriptor_t endpoint;
	uint8_t bRefresh;
	uint8_t bSynchAddress;
} usb_audio_endpoint_descriptor_t;

typedef struct USB_PACK {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint8_t bDescriptorSubtype;
	uint8_t bNumEmbMIDIJack;
	uint8_t baAssocJackID;
} usb_midi_endpoint_descriptor_t;

typedef struct USB_PACK {
	usb_configuration_descriptor_t configuration;

	usb_interface_descriptor_t audio_interface;
	usb_audio_header_descriptor_t audio_header;

	usb_interface_descriptor_t midi_interface;
	usb_midi_header_descriptor_t midi_header;
	usb_midi_in_jack_descriptor_t in_embedded;
	usb_midi_in_jack_descriptor_t in_external;
	usb_midi_out_jack_descriptor_t out_embedded;
	usb_midi_out_jack_descriptor_t out_external;
	usb_audio_endpoint_descriptor_t midi_ep_out;
	usb_midi_endpoint_descriptor_t midi_ep_out_jacks;
	usb_audio_endpoint_descriptor_t midi_ep_in;
	usb_midi_endpoint_descriptor_t midi_ep_in_jacks;

	usb_interface_association_descriptor_t iad;
	usb_interface_descriptor_t interface_comm;
	usb_cdc_header_functional_descriptor_t cdc_header;
	usb_cdc_abstract_control_managment_descriptor_t cdc_acm;
	usb_cdc_call_managment_functional_descriptor_t cdc_call_mgmt;
	usb_cdc_union_functional_descriptor_t cdc_union;
	usb_endpoint_descriptor_t ep_comm;
	usb_interface_descriptor_t interface_data;
	usb_endpoint_descriptor_t ep_in;
	usb_endpoint_descriptor_t ep_out;

	usb_interface_descriptor_t bulk_interface;
	usb_endpoint_descriptor_t bulk_ep_out;
	usb_endpoint_descriptor_t bulk_ep_in;
} usb_configuration_hierarchy_t;

typedef struct USB_PACK {
	usb_binary_object_store_descriptor_t bos;
	usb_winusb_capability_descriptor_t winusb;
} usb_bos_hierarchy_t;

typedef struct USB_PACK {
	usb_winusb_subset_header_function_t header;
	usb_winusb_feature_compatble_id_t comp_id;
	usb_winusb_feature_reg_property_guids_t property;
} usb_msos_descriptor_subset_t;

typedef struct USB_PACK {
	usb_winusb_set_header_descriptor_t header;
	usb_msos_descriptor_subset_t subset;
} usb_msos_descriptor_set_t;

extern const usb_device_descriptor_t usb_device_descriptor;
extern const usb_configuration_hierarchy_t usb_configuration_hierarchy;
extern const usb_bos_hierarchy_t usb_bos_hierarchy;
extern const usb_msos_descriptor_set_t usb_msos_descriptor_set;
extern const usb_string_descriptor_zero_t usb_string_descriptor_zero;
extern const char *const usb_strings[USB_STR_COUNT];
extern const usb_class_handler_t usb_class_handlers[2];
extern char usb_serial_number[16];

#endif
