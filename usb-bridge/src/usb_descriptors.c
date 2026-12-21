// SPDX-License-Identifier: BSD-3-Clause
// Based on free-dap's platform/samd11/usb_descriptors.c, Copyright (c) 2017-2022, Alex Taradov.

#include <stdalign.h>
#include "usb_descriptors.h"

#define JACK_EMBEDDED        1
#define JACK_EXTERNAL        2

// Jack IDs. An "in" jack is where MIDI enters this device, from the computer or from the pedal.
#define JACK_FROM_HOST       1
#define JACK_FROM_PEDAL      2
#define JACK_TO_HOST         3
#define JACK_TO_PEDAL        4

// From the MIDI header up to the endpoints' jack lists, as USB MIDI 1.0 section 6.1.2.1 says.
#define MIDI_CLASS_LENGTH    (sizeof(usb_midi_header_descriptor_t) + \
    2 * sizeof(usb_midi_in_jack_descriptor_t) + 2 * sizeof(usb_midi_out_jack_descriptor_t) + \
    2 * (sizeof(usb_audio_endpoint_descriptor_t) + sizeof(usb_midi_endpoint_descriptor_t)))

#define MIDI_IN_JACK(type, id) {                                              \
    .bLength             = sizeof(usb_midi_in_jack_descriptor_t),             \
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,                       \
    .bDescriptorSubtype  = 2,                                                 \
    .bJackType           = type,                                              \
    .bJackID             = id,                                                \
    .iJack               = USB_STR_PRODUCT }

#define MIDI_OUT_JACK(type, id, source) {                                     \
    .bLength             = sizeof(usb_midi_out_jack_descriptor_t),            \
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,                       \
    .bDescriptorSubtype  = 3,                                                 \
    .bJackType           = type,                                              \
    .bJackID             = id,                                                \
    .bNrInputPins        = 1,                                                 \
    .baSourceID          = source,                                            \
    .baSourcePin         = 1,                                                 \
    .iJack               = USB_STR_PRODUCT }

#define MIDI_ENDPOINT(address) {                                              \
    .endpoint = {                                                             \
      .bLength           = sizeof(usb_audio_endpoint_descriptor_t),           \
      .bDescriptorType   = USB_ENDPOINT_DESCRIPTOR,                           \
      .bEndpointAddress  = address,                                           \
      .bmAttributes      = USB_BULK_ENDPOINT,                                 \
      .wMaxPacketSize    = 64,                                                \
      .bInterval         = 0 },                                               \
    .bRefresh            = 0,                                                 \
    .bSynchAddress       = 0 }

#define MIDI_ENDPOINT_JACK(id) {                                              \
    .bLength             = sizeof(usb_midi_endpoint_descriptor_t),            \
    .bDescriptorType     = 0x25, /* class-specific endpoint */                \
    .bDescriptorSubtype  = 1,                                                 \
    .bNumEmbMIDIJack     = 1,                                                 \
    .baAssocJackID       = id }

const alignas(4) usb_device_descriptor_t usb_device_descriptor =
{
  .bLength            = sizeof(usb_device_descriptor_t),
  .bDescriptorType    = USB_DEVICE_DESCRIPTOR,
  .bcdUSB             = USB_BCD_VERSION,
  .bDeviceClass       = USB_DEVICE_CLASS_MISCELLANEOUS,
  .bDeviceSubClass    = USB_DEVICE_SUBCLASS_COMMON,
  .bDeviceProtocol    = USB_DEVICE_PROTOCOL_INTERFACE_ASSOCIATION,
  .bMaxPacketSize0    = USB_CTRL_EP_SIZE,
  // The IDs of Seeed's own debugger firmware for this board, so tools that look for them still work.
  // For personal use only: don't distribute devices with them.
  .idVendor           = 0x2886,
  .idProduct          = 0x0068,
  .bcdDevice          = 0x0200,
  .iManufacturer      = USB_STR_MANUFACTURER,
  .iProduct           = USB_STR_PRODUCT,
  .iSerialNumber      = USB_STR_SERIAL_NUMBER,
  .bNumConfigurations = 1,
};

const alignas(4) usb_configuration_hierarchy_t usb_configuration_hierarchy =
{
  .configuration =
  {
    .bLength             = sizeof(usb_configuration_descriptor_t),
    .bDescriptorType     = USB_CONFIGURATION_DESCRIPTOR,
    .wTotalLength        = sizeof(usb_configuration_hierarchy_t),
    .bNumInterfaces      = USB_INTF_COUNT,
    .bConfigurationValue = 1,
    .iConfiguration      = 0,
    .bmAttributes        = USB_ATTRIBUTE_BUS_POWERED,
    .bMaxPower           = USB_MAX_POWER(500),
  },

  // USB MIDI: an empty audio control interface, then the MIDI interface with one port each way
  .audio_interface =
  {
    .bLength             = sizeof(usb_interface_descriptor_t),
    .bDescriptorType     = USB_INTERFACE_DESCRIPTOR,
    .bInterfaceNumber    = USB_INTF_AUDIO,
    .bAlternateSetting   = 0,
    .bNumEndpoints       = 0,
    .bInterfaceClass     = 1, // audio
    .bInterfaceSubClass  = 1, // control
    .bInterfaceProtocol  = 0,
    .iInterface          = 0,
  },

  .audio_header =
  {
    .bLength             = sizeof(usb_audio_header_descriptor_t),
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,
    .bDescriptorSubtype  = 1, // header
    .bcdADC              = 0x0100,
    .wTotalLength        = sizeof(usb_audio_header_descriptor_t),
    .bInCollection       = 1,
    .baInterfaceNr       = USB_INTF_MIDI,
  },

  .midi_interface =
  {
    .bLength             = sizeof(usb_interface_descriptor_t),
    .bDescriptorType     = USB_INTERFACE_DESCRIPTOR,
    .bInterfaceNumber    = USB_INTF_MIDI,
    .bAlternateSetting   = 0,
    .bNumEndpoints       = 2,
    .bInterfaceClass     = 1, // audio
    .bInterfaceSubClass  = 3, // MIDI streaming
    .bInterfaceProtocol  = 0,
    .iInterface          = 0,
  },

  .midi_header =
  {
    .bLength             = sizeof(usb_midi_header_descriptor_t),
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,
    .bDescriptorSubtype  = 1, // header
    .bcdMSC              = 0x0100,
    .wTotalLength        = MIDI_CLASS_LENGTH,
  },

  .in_embedded  = MIDI_IN_JACK(JACK_EMBEDDED, JACK_FROM_HOST),
  .in_external  = MIDI_IN_JACK(JACK_EXTERNAL, JACK_FROM_PEDAL),
  .out_embedded = MIDI_OUT_JACK(JACK_EMBEDDED, JACK_TO_HOST, JACK_FROM_PEDAL),
  .out_external = MIDI_OUT_JACK(JACK_EXTERNAL, JACK_TO_PEDAL, JACK_FROM_HOST),

  .midi_ep_out       = MIDI_ENDPOINT(USB_OUT_ENDPOINT | USB_MIDI_EP_RECV),
  .midi_ep_out_jacks = MIDI_ENDPOINT_JACK(JACK_FROM_HOST),
  .midi_ep_in        = MIDI_ENDPOINT(USB_IN_ENDPOINT | USB_MIDI_EP_SEND),
  .midi_ep_in_jacks  = MIDI_ENDPOINT_JACK(JACK_TO_HOST),

  // Serial console
  .iad =
  {
    .bLength             = sizeof(usb_interface_association_descriptor_t),
    .bDescriptorType     = USB_INTERFACE_ASSOCIATION_DESCRIPTOR,
    .bFirstInterface     = USB_INTF_CDC_COMM,
    .bInterfaceCount     = 2,
    .bFunctionClass      = USB_CDC_COMM_CLASS,
    .bFunctionSubClass   = USB_CDC_ACM_SUBCLASS,
    .bFunctionProtocol   = 0,
    .iFunction           = USB_STR_CONSOLE,
  },

  .interface_comm =
  {
    .bLength             = sizeof(usb_interface_descriptor_t),
    .bDescriptorType     = USB_INTERFACE_DESCRIPTOR,
    .bInterfaceNumber    = USB_INTF_CDC_COMM,
    .bAlternateSetting   = 0,
    .bNumEndpoints       = 1,
    .bInterfaceClass     = USB_CDC_COMM_CLASS,
    .bInterfaceSubClass  = USB_CDC_ACM_SUBCLASS,
    .bInterfaceProtocol  = 0,
    .iInterface          = 0,
  },

  .cdc_header =
  {
    .bFunctionalLength   = sizeof(usb_cdc_header_functional_descriptor_t),
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,
    .bDescriptorSubtype  = USB_CDC_HEADER_SUBTYPE,
    .bcdCDC              = USB_CDC_BCD_VERSION,
  },

  .cdc_acm =
  {
    .bFunctionalLength   = sizeof(usb_cdc_abstract_control_managment_descriptor_t),
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,
    .bDescriptorSubtype  = USB_CDC_ACM_SUBTYPE,
    .bmCapabilities      = USB_CDC_ACM_SUPPORT_LINE_REQUESTS | USB_CDC_ACM_SUPPORT_SENDBREAK_REQUESTS,
  },

  .cdc_call_mgmt =
  {
    .bFunctionalLength   = sizeof(usb_cdc_call_managment_functional_descriptor_t),
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,
    .bDescriptorSubtype  = USB_CDC_CALL_MGMT_SUBTYPE,
    .bmCapabilities      = USB_CDC_CALL_MGMT_OVER_DCI,
    .bDataInterface      = USB_INTF_CDC_DATA,
  },

  .cdc_union =
  {
    .bFunctionalLength   = sizeof(usb_cdc_union_functional_descriptor_t),
    .bDescriptorType     = USB_CS_INTERFACE_DESCRIPTOR,
    .bDescriptorSubtype  = USB_CDC_UNION_SUBTYPE,
    .bMasterInterface    = USB_INTF_CDC_COMM,
    .bSlaveInterface0    = USB_INTF_CDC_DATA,
  },

  .ep_comm =
  {
    .bLength             = sizeof(usb_endpoint_descriptor_t),
    .bDescriptorType     = USB_ENDPOINT_DESCRIPTOR,
    .bEndpointAddress    = USB_IN_ENDPOINT | USB_CDC_EP_COMM,
    .bmAttributes        = USB_INTERRUPT_ENDPOINT,
    .wMaxPacketSize      = 64,
    .bInterval           = 1,
  },

  .interface_data =
  {
    .bLength             = sizeof(usb_interface_descriptor_t),
    .bDescriptorType     = USB_INTERFACE_DESCRIPTOR,
    .bInterfaceNumber    = USB_INTF_CDC_DATA,
    .bAlternateSetting   = 0,
    .bNumEndpoints       = 2,
    .bInterfaceClass     = USB_CDC_DATA_CLASS,
    .bInterfaceSubClass  = USB_CDC_NO_SUBCLASS,
    .bInterfaceProtocol  = 0,
    .iInterface          = 0,
  },

  .ep_in =
  {
    .bLength             = sizeof(usb_endpoint_descriptor_t),
    .bDescriptorType     = USB_ENDPOINT_DESCRIPTOR,
    .bEndpointAddress    = USB_IN_ENDPOINT | USB_CDC_EP_SEND,
    .bmAttributes        = USB_BULK_ENDPOINT,
    .wMaxPacketSize      = 64,
    .bInterval           = 0,
  },

  .ep_out =
  {
    .bLength             = sizeof(usb_endpoint_descriptor_t),
    .bDescriptorType     = USB_ENDPOINT_DESCRIPTOR,
    .bEndpointAddress    = USB_OUT_ENDPOINT | USB_CDC_EP_RECV,
    .bmAttributes        = USB_BULK_ENDPOINT,
    .wMaxPacketSize      = 64,
    .bInterval           = 0,
  },

  // CMSIS-DAP v2
  .bulk_interface =
  {
    .bLength             = sizeof(usb_interface_descriptor_t),
    .bDescriptorType     = USB_INTERFACE_DESCRIPTOR,
    .bInterfaceNumber    = USB_INTF_BULK,
    .bAlternateSetting   = 0,
    .bNumEndpoints       = 2,
    .bInterfaceClass     = USB_DEVICE_CLASS_VENDOR_SPECIFIC,
    .bInterfaceSubClass  = 0,
    .bInterfaceProtocol  = 0,
    .iInterface          = USB_STR_DAP,
  },

  .bulk_ep_out =
  {
    .bLength             = sizeof(usb_endpoint_descriptor_t),
    .bDescriptorType     = USB_ENDPOINT_DESCRIPTOR,
    .bEndpointAddress    = USB_OUT_ENDPOINT | USB_BULK_EP_RECV,
    .bmAttributes        = USB_BULK_ENDPOINT,
    .wMaxPacketSize      = 64,
    .bInterval           = 0,
  },

  .bulk_ep_in =
  {
    .bLength             = sizeof(usb_endpoint_descriptor_t),
    .bDescriptorType     = USB_ENDPOINT_DESCRIPTOR,
    .bEndpointAddress    = USB_IN_ENDPOINT | USB_BULK_EP_SEND,
    .bmAttributes        = USB_BULK_ENDPOINT,
    .wMaxPacketSize      = 64,
    .bInterval           = 0,
  },
};

const alignas(4) usb_bos_hierarchy_t usb_bos_hierarchy =
{
  .bos =
  {
    .bLength             = sizeof(usb_binary_object_store_descriptor_t),
    .bDescriptorType     = USB_BINARY_OBJECT_STORE_DESCRIPTOR,
    .wTotalLength        = sizeof(usb_bos_hierarchy_t),
    .bNumDeviceCaps      = 1,
  },

  .winusb =
  {
    .bLength                = sizeof(usb_winusb_capability_descriptor_t),
    .bDescriptorType        = USB_DEVICE_CAPABILITY_DESCRIPTOR,
    .bDevCapabilityType     = USB_DEVICE_CAPABILITY_PLATFORM,
    .bReserved              = 0,
    .PlatformCapabilityUUID = USB_WINUSB_PLATFORM_CAPABILITY_ID,
    .dwWindowsVersion       = USB_WINUSB_WINDOWS_VERSION,
    .wMSOSDescriptorSetTotalLength = sizeof(usb_msos_descriptor_set_t),
    .bMS_VendorCode         = USB_WINUSB_VENDOR_CODE,
    .bAltEnumCode           = 0,
  },
};

const alignas(4) usb_msos_descriptor_set_t usb_msos_descriptor_set =
{
  .header =
  {
    .wLength             = sizeof(usb_winusb_set_header_descriptor_t),
    .wDescriptorType     = USB_WINUSB_SET_HEADER_DESCRIPTOR,
    .dwWindowsVersion    = USB_WINUSB_WINDOWS_VERSION,
    .wDescriptorSetTotalLength = sizeof(usb_msos_descriptor_set_t),
  },

  .subset =
  {
    .header = {
      .wLength           = sizeof(usb_winusb_subset_header_function_t),
      .wDescriptorType   = USB_WINUSB_SUBSET_HEADER_FUNCTION,
      .bFirstInterface   = USB_INTF_BULK,
      .bReserved         = 0,
      .wSubsetLength     = sizeof(usb_msos_descriptor_subset_t),
    },

    .comp_id =
    {
      .wLength           = sizeof(usb_winusb_feature_compatble_id_t),
      .wDescriptorType   = USB_WINUSB_FEATURE_COMPATBLE_ID,
      .CompatibleID      = "WINUSB\0\0",
      .SubCompatibleID   = { 0 },
    },

    .property =
    {
      .wLength             = sizeof(usb_winusb_feature_reg_property_guids_t),
      .wDescriptorType     = USB_WINUSB_FEATURE_REG_PROPERTY,
      .wPropertyDataType   = USB_WINUSB_PROPERTY_DATA_TYPE_MULTI_SZ,
      .wPropertyNameLength = sizeof(usb_msos_descriptor_set.subset.property.PropertyName),
      .PropertyName        = {
          'D',0,'e',0,'v',0,'i',0,'c',0,'e',0,'I',0,'n',0,'t',0,'e',0,'r',0,'f',0,'a',0,'c',0,'e',0,
          'G',0,'U',0,'I',0,'D',0,'s',0, 0, 0 },
      .wPropertyDataLength = sizeof(usb_msos_descriptor_set.subset.property.PropertyData),
      .PropertyData        = {
          '{',0,'C',0,'D',0,'B',0,'3',0,'B',0,'5',0,'A',0,'D',0,'-',0,'2',0,'9',0,'3',0,'B',0,'-',0,
          '4',0,'6',0,'6',0,'3',0,'-',0,'A',0,'A',0,'3',0,'6',0,'-',0,'1',0,'A',0,'A',0,'E',0,'4',0,
          '6',0,'4',0,'6',0,'3',0,'7',0,'7',0,'6',0,'}',0, 0, 0, 0, 0 },
    },
  },
};

const alignas(4) usb_string_descriptor_zero_t usb_string_descriptor_zero =
{
  .bLength         = sizeof(usb_string_descriptor_zero_t),
  .bDescriptorType = USB_STRING_DESCRIPTOR,
  .wLANGID         = USB_LANGID_ENGLISH,
};

const char *const usb_strings[USB_STR_COUNT] =
{
  [USB_STR_ZERO]          = "",
  [USB_STR_MANUFACTURER]  = "Toe Pedal",
  [USB_STR_PRODUCT]       = "Toe Pedal",
  [USB_STR_SERIAL_NUMBER] = usb_serial_number,
  [USB_STR_CONSOLE]       = "Toe Pedal console",
  [USB_STR_DAP]           = "Toe Pedal CMSIS-DAP v2",
};

const usb_class_handler_t usb_class_handlers[2] =
{
  usb_cdc_handle_request,
  usb_winusb_handle_request,
};

char usb_serial_number[16];
