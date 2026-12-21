/*
 * EXPERIMENT (not part of the Fabricate submission):
 * 8BitDo 2.4G dongle (stock report format)  ->  Pico 2 W  ->  Bluetooth  ->  Nintendo Switch as a Pro Controller.
 *
 *   GP16 (D+) / GP17 (D-)  -> USB-A socket holding the 8BitDo dongle   (Pico = USB host, PIO-USB)
 *   Bluetooth (CYW43)      -> Switch                                    (Pico = classic BT HID "Pro Controller")
 *
 * Arduino IDE (Earle Philhower "Raspberry Pi Pico/RP2040/RP2350" core), Board: Raspberry Pi Pico 2 W
 *   CPU Speed:          120 MHz               <- required
 *   USB Stack:          Adafruit TinyUSB      <- required
 *   IP/Bluetooth Stack: IPv4 + Bluetooth      <- required (classic BT HID)
 *   Library:            "Pico PIO USB" (sekigon-gonnoc)
 *
 * Pair it: Switch > Controllers > Change Grip/Order, then power the Pico. After that, press any pad button (4+ s after
 * power-up) and it calls the Switch back (RECONNECT). The Serial monitor (USB CDC) prints progress.
 *
 * Triggers: the wake bytes put the dongle in Xbox 360 mode (00 14 ... reports) where ZL/ZR are mapped (convertXbox);
 * the wake is retried until such a report arrives.
 * Rumble: Switch rumble -> Xbox motor packet to the dongle (needs Xbox mode, see Triggers).
 * What is NOT done: shoulder buttons / stick
 * clicks / Home in the STOCK layout (their bytes are not mapped yet - add rows to BUTTONS below), diagonal d-pad.
 * The stock-format layout used here comes from a capture of the dongle: bytes 0-7 = four 16-bit LE axes centred on
 * 0x8000 (a guess: LX LY RX RY), byte 10 = face buttons / + / -, byte 11 = d-pad.
 */
#include "PicoBluetoothHID.h"          // classic BT HID device (arduino-pico); include before TinyUSB
#include "pio_usb.h"
#include "Adafruit_TinyUSB.h"
#include "host/usbh_pvt.h"            // class-driver API (not included by Adafruit_TinyUSB.h)
#include "pico/critical_section.h"
#include "pico/unique_id.h"

// ---------------- options ----------------
#define PIN_USB_HOST_DP 16     // D+ ; D- is the next pin. Use 18 on the new PCB.
#define POSITIONAL      1      // 1: pad A (bottom) -> Switch B (bottom). 0: by label (A->A)
#define STICK_DEADZONE  3      // percent of full travel
#define INVERT_LY       0      // set 1 if "stick up" shows as down
#define INVERT_RY       0
#define SEND_MS         15     // input report period over Bluetooth (~66 Hz)
#define RECONNECT       1      // page the paired Switch when a pad button is pressed (not at boot: that blocked pairing); retries 4x
#define AUTO_PAIR_LR    1      // hold L+R for 6 s after the handshake so Change Grip/Order accepts the controller

// ---------------- protocol core (hardware independent, from your pico_bridge_rgb) ----------------
static critical_section_t gCs;
#define SPC_LOCK()   critical_section_enter_blocking(&gCs)
#define SPC_UNLOCK() critical_section_exit(&gCs)
#include "switchpro_core.h"
#include "pro_desc_bt.h"
static spc::Core gCore;

// =====================================================================================
// Button map for the stock dongle report. Add a row per button once you have found its byte + bit.
//   field: 0 = right byte (Y X B A R ZR), 1 = shared byte (- + R3 L3 Home Capture), 2 = left byte (D-pad L ZL)
// =====================================================================================
struct BtnMap { uint8_t byteIdx; uint8_t mask; uint8_t field; uint8_t sw; };
static const BtnMap BUTTONS[] = {
  // byte 10 (measured): 01 A, 02 B, 04 X, 08 Y, 40 minus, 80 plus   (labels = the pad's Xbox-style letters)
#if POSITIONAL
  {10, 0x01, 0, spc::B_B}, {10, 0x02, 0, spc::B_A}, {10, 0x04, 0, spc::B_Y}, {10, 0x08, 0, spc::B_X},
#else
  {10, 0x01, 0, spc::B_A}, {10, 0x02, 0, spc::B_B}, {10, 0x04, 0, spc::B_X}, {10, 0x08, 0, spc::B_Y},
#endif
  {10, 0x40, 1, spc::S_MINUS}, {10, 0x80, 1, spc::S_PLUS},
  // TODO measure and add: bumpers (spc::L_L / spc::B_R), triggers (spc::L_ZL / spc::B_ZR),
  //      stick clicks (spc::S_L3 / spc::S_R3), Home (spc::S_HOME), Capture (spc::S_CAP)
};

// =====================================================================================
// Bluetooth side
// =====================================================================================
static uint8_t gDevIdSdp[100];
static volatile bool gBtOpened = false, gBtClosed = false;
static volatile uint32_t gLrUntil = 0;                       // hold L+R until this millis() so Change Grip/Order registers us

extern "C" void hid_device_accept_truncated_hid_reports(bool accept_truncated);

// Data the Switch sends us on the interrupt channel: report 0x01 (rumble + subcommand), 0x10 (rumble only)
static volatile uint32_t gOutCount = 0, gLastOutId = 0;      // diagnostics: what the console sent us
static void onBtData(uint16_t cid, hid_report_type_t_bt type, uint16_t report_id, int size, uint8_t* report) {
  (void) cid; (void) type;
  gOutCount++; gLastOutId = report_id;
  gCore.onOutput((uint8_t) report_id, report, size, millis());
}

// ---- reconnect: remember who we paired with (BTstack's link key list, plus whoever connects this session) ----
static bd_addr_t gPeers[4];
static uint8_t gNPeers = 0, gPeerIx = 0;
static volatile bool gActivity = false;                      // set by core 1 on each fresh pad button press
static void addPeer(const uint8_t* a) {
  for (uint8_t i = 0; i < gNPeers; i++) if (!memcmp(gPeers[i], a, 6)) return;
  if (gNPeers < 4) memcpy(gPeers[gNPeers++], a, 6);
}
static void loadPeers() {                                    // keys saved by earlier pairings
  BluetoothLock lock;
  btstack_link_key_iterator_t it;
  bd_addr_t a; link_key_t k; link_key_type_t t;
  if (gap_link_key_iterator_init(&it)) {
    while (gap_link_key_iterator_get_next(&it, a, k, &t)) addPeer(a);
    gap_link_key_iterator_done(&it);
  }
}

// diagnostics: why does a page to the Switch fail? (status 0x04 = no answer, 0x05/0x06 = pairing key refused, 0x3E = failed to establish)
static btstack_packet_callback_registration_t gDiagReg;
static volatile bool gPageFailed = false;                     // an outgoing page ended with an error (0x0F = the Switch refused our address)
static void diagHandler(uint8_t type, uint16_t, uint8_t* pkt, uint16_t) {
  if (type != HCI_EVENT_PACKET) return;
  switch (hci_event_packet_get_type(pkt)) {
    case HCI_EVENT_CONNECTION_COMPLETE:
    {
      uint8_t st = hci_event_connection_complete_get_status(pkt);
      Serial.printf("[bt] link up status=0x%02X\n", st);
      if (st != 0 && st != 0x0B) {                       // failed page: make sure we stay findable/connectable for the Switch's own pairing
        gPageFailed = true;
        gap_discoverable_control(0); gap_discoverable_control(1);
        gap_connectable_control(0);  gap_connectable_control(1);
      }
      break;
    }
    case HCI_EVENT_DISCONNECTION_COMPLETE:
      Serial.printf("[bt] link down status=0x%02X reason=0x%02X\n", hci_event_disconnection_complete_get_status(pkt), hci_event_disconnection_complete_get_reason(pkt)); break;
    case HCI_EVENT_AUTHENTICATION_COMPLETE_EVENT:
      Serial.printf("[bt] auth status=0x%02X\n", hci_event_authentication_complete_get_status(pkt)); break;
    case HCI_EVENT_HID_META:
      if (hci_event_hid_meta_get_subevent_code(pkt) == HID_SUBEVENT_CONNECTION_OPENED)
        Serial.printf("[bt] hid open status=0x%02X\n", hid_subevent_connection_opened_get_status(pkt));
      break;
  }
}

static void startBluetooth() {
  BluetoothLock lock;
  // CoD 0x2508 = peripheral / gamepad, country code 0x21 = US
  gDiagReg.callback = &diagHandler;
  hci_add_event_handler(&gDiagReg);
  gap_set_bondable_mode(1);                             // the Switch bonds with the controller (a working Pico W example does this)
  PicoBluetoothHID.startHID("Pro Controller", "Pro Controller", 0x2508, 0x21, PRO_DESC_BT, sizeof(PRO_DESC_BT));
  // The library registers a BlueKitchen Device ID record; the Switch wants Nintendo's USB VID/PID 057E:2009.
  sdp_unregister_service(0x10003);
  device_id_create_sdp_record(gDevIdSdp, 0x10003, DEVICE_ID_VENDOR_ID_SOURCE_USB, 0x057E, 0x2009, 0x0210);
  sdp_register_service(gDevIdSdp);
  gap_discoverable_control(1);                          // be found by the Switch's inquiry...
  gap_connectable_control(1);                           // ...and accept its connection
  hid_device_accept_truncated_hid_reports(true);        // the Switch sends shorter output reports than the descriptor says
  hid_device_register_report_data_callback(onBtData);
}

// =====================================================================================
// Host side: 8BitDo 2.4G dongle, vendor-class interface, IN 0x84 (15-byte reports)
// =====================================================================================
#define MAX_EP 4
struct VEp { uint8_t addr; uint8_t type; uint16_t size; };
struct VDev {
  bool used = false;
  uint8_t daddr = 0;
  VEp ep[MAX_EP];
  uint8_t nep = 0;
};
static VDev vdev;
static uint8_t inBuf[64];
static uint8_t gRaw[16];
static volatile bool gHaveRaw = false;
static volatile bool gXbox = false;                      // last report was Xbox 360 format (00 14 ...), the only one with triggers mapped
static volatile uint32_t gInCount = 0, gXferDone = 0, gLastLen = 0;
static volatile int gLastResult = -1, gOutRes = -1;
static volatile uint32_t gWakeTries = 0, gOutDone = 0;
static uint8_t outBuf[8];
static volatile bool gHostStarted = false;
Adafruit_USBH_Host USBHost;

static bool v_init(void) { return true; }
static bool v_deinit(void) { return true; }

static uint16_t v_open(uint8_t rhport, uint8_t daddr, const tusb_desc_interface_t* itf, uint16_t max_len) {
  (void) rhport;
  if (itf->bInterfaceClass != 0xFF) return 0;            // vendor class only
  if (vdev.used || itf->bNumEndpoints == 0) return 0;

  uint16_t len = 0;
  const uint8_t* p = (const uint8_t*) itf;
  const uint8_t* end = p + max_len;
  vdev = VDev();
  vdev.daddr = daddr;

  len += p[0]; p += p[0];
  uint8_t eps = 0;
  while (p < end && eps < itf->bNumEndpoints) {
    if (p[1] == TUSB_DESC_INTERFACE) break;
    if (p[1] == TUSB_DESC_ENDPOINT) {
      const tusb_desc_endpoint_t* e = (const tusb_desc_endpoint_t*) p;
      if (!tuh_edpt_open(daddr, e)) return 0;
      if (vdev.nep < MAX_EP) {
        vdev.ep[vdev.nep].addr = e->bEndpointAddress;
        vdev.ep[vdev.nep].type = e->bmAttributes.xfer;
        vdev.ep[vdev.nep].size = tu_edpt_packet_size(e);
        vdev.nep++;
      }
      eps++;
    }
    len += p[0]; p += p[0];
  }
  vdev.used = true;
  return len;
}

static void submit_in(void) {
  for (uint8_t i = 0; i < vdev.nep; i++) {
    uint8_t a = vdev.ep[i].addr;
    if (tu_edpt_dir(a) == TUSB_DIR_IN && vdev.ep[i].type == TUSB_XFER_INTERRUPT) {
      uint16_t n = vdev.ep[i].size < sizeof(inBuf) ? vdev.ep[i].size : sizeof(inBuf);
      if (usbh_edpt_claim(vdev.daddr, a)) {
        if (!usbh_edpt_xfer(vdev.daddr, a, inBuf, n)) usbh_edpt_release(vdev.daddr, a);
      }
      return;
    }
  }
}

static bool v_set_config(uint8_t daddr, uint8_t itf_num) {
  submit_in();
  usbh_driver_set_config_complete(daddr, itf_num);
  return true;
}

static bool v_xfer_cb(uint8_t daddr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred) {
  (void) daddr;
  if (tu_edpt_dir(ep_addr) == TUSB_DIR_IN) {
    gXferDone++; gLastResult = (int) result; gLastLen = xferred;   // diagnostics
    if (result == XFER_RESULT_SUCCESS && xferred >= 12) {       // need at least up to byte 11
      gXbox = (inBuf[0] == 0x00 && inBuf[1] == 0x14);
      memcpy(gRaw, inBuf, xferred < sizeof(gRaw) ? xferred : sizeof(gRaw));
      gHaveRaw = true;
      gInCount++;
    }
    if (vdev.used) submit_in();
  } else {
    gOutDone++; gOutRes = (int) result;                         // diagnostics: did the wake write complete?
  }
  return true;
}

static void v_close(uint8_t daddr) {
  if (vdev.daddr == daddr) { vdev.used = false; vdev.nep = 0; gHaveRaw = false; gXbox = false; gWakeTries = 0; }
}

static const usbh_class_driver_t vendorDriver = { "8BITDO-STOCK", v_init, v_deinit, v_open, v_set_config, v_xfer_cb, v_close };

const usbh_class_driver_t* usbh_app_driver_get_cb(uint8_t* driver_count) {
  *driver_count = 1;
  return &vendorDriver;
}

// Wake command. Your old Xbox-mode sketch needed 01 03 06 on the OUT endpoint before the dongle streamed; on the PC
// the dongle may have been woken by Windows first. Set WAKE_DONGLE 0 to turn this off.
#define WAKE_DONGLE 1
static bool sendOut(const uint8_t* d, uint16_t n) {       // first interrupt OUT endpoint; never blocks
  for (uint8_t i = 0; i < vdev.nep; i++) {
    uint8_t a = vdev.ep[i].addr;
    if (tu_edpt_dir(a) == TUSB_DIR_OUT) {
      if (!usbh_edpt_claim(vdev.daddr, a)) return false;
      memcpy(outBuf, d, n);
      if (!usbh_edpt_xfer(vdev.daddr, a, outBuf, n)) { usbh_edpt_release(vdev.daddr, a); return false; }
      return true;
    }
  }
  return false;
}

static void wakeService(void) {
  static uint32_t t0 = 0, last = 0;
  if (!vdev.used) { t0 = 0; return; }
  uint32_t now = millis();
  if (!t0) { t0 = now; last = now; return; }
  if (now - t0 < 500) return;
  if (!gXbox && gWakeTries < 60 && now - last >= 1000) {         // retry once a second until Xbox-mode reports flow (stock mode has no trigger map)
    static const uint8_t wake[3] = {0x01, 0x03, 0x06};
    gWakeTries++;
    sendOut(wake, 3);
    last = now;
  }
}

// ---- rumble: Switch HD rumble (0..100) -> Xbox 360 motor packet 00 08 00 L R 00 00 00 (same as the USB firmware) ----
#define RUMBLE_GAIN 150     // % boost, pad motors are weak
#define RUMBLE_MIN  12      // min nonzero %
static uint8_t shape(uint8_t v) {                            // 0..100 -> 0..255
  if (!v) return 0;
  int x = v * RUMBLE_GAIN / 100;
  if (x < RUMBLE_MIN) x = RUMBLE_MIN;
  if (x > 100) x = 100;
  return (uint8_t)(x * 255 / 100);
}
static void rumbleService(void) {
  static uint8_t lastL = 0, lastR = 0;
  static uint32_t lastSend = 0;
  if (!(vdev.used && gXbox)) { lastL = lastR = 0; return; }  // only Xbox mode understands this packet
  uint32_t now = millis();
  uint8_t l, r;
  gCore.getRumble(l, r, now);                                // 0 if the Switch stopped asking
  uint8_t L = shape(l), R = shape(r);
  bool changed = (L != lastL) || (R != lastR);
  uint32_t since = now - lastSend;
  // send on change (12 ms min), resend every 250 ms while on so the dongle doesnt time it out
  if ((changed && since >= 12) || (!changed && (L | R) && since >= 250)) {
    const uint8_t pkt[8] = {0x00, 0x08, 0x00, L, R, 0x00, 0x00, 0x00};
    if (sendOut(pkt, 8)) { lastL = L; lastR = R; lastSend = now; }
  }
}

// ---- stock dongle report -> Switch Pro state ----
static uint16_t mapAxis(uint16_t raw, bool invert) {         // raw: 16 bit, centre 0x8000
  int d = ((int) raw - 0x8000) >> 4;                         // -2048..2047
  const int dz = 2048 * STICK_DEADZONE / 100;
  if (d > -dz && d < dz) d = 0;
  else if (d > 0) d = (d - dz) * 2047 / (2047 - dz);
  else d = (d + dz) * 2048 / (2048 - dz);
  int o = d * spc::STICK_RANGE / 2048;
  if (invert) o = -o;
  o += spc::STICK_CENTER;
  if (o < 0) o = 0;
  if (o > 4095) o = 4095;
  return (uint16_t) o;
}

static void convert(const uint8_t* r, spc::Input& o) {
  using namespace spc;
  o = spc::Input();                                          // (plain "Input" clashes with a BTstack enum)
  for (const BtnMap& b : BUTTONS) {
    if (r[b.byteIdx] & b.mask) {
      if (b.field == 0) o.right |= b.sw;
      else if (b.field == 1) o.shared |= b.sw;
      else o.left |= b.sw;
    }
  }
  // byte 11 (measured): 04 up, 0c right, 14 down, 1c left = pressed flag 0x04 + direction in bits 3-4
  if (r[11] & 0x04) {
    switch ((r[11] >> 3) & 3) {
      case 0: o.left |= L_UP; break;
      case 1: o.left |= L_RIGHT; break;
      case 2: o.left |= L_DOWN; break;
      case 3: o.left |= L_LEFT; break;
    }
  }
  auto ax = [&](int i) { return (uint16_t)(r[i] | (r[i + 1] << 8)); };
  o.lx = mapAxis(ax(0), false);
  o.ly = mapAxis(ax(2), INVERT_LY);
  o.rx = mapAxis(ax(4), false);
  o.ry = mapAxis(ax(6), INVERT_RY);
}

// Xbox 360 wired report (what the old sketch measured): 00 14 <btn lo> <btn hi> LT RT LX LY RX RY (int16 LE)
static void convertXbox(const uint8_t* r, spc::Input& o) {
  o = spc::Input();
  const uint8_t b2 = r[2], b3 = r[3];
  if (b2 & 0x01) o.left |= spc::L_UP;
  if (b2 & 0x02) o.left |= spc::L_DOWN;
  if (b2 & 0x04) o.left |= spc::L_LEFT;
  if (b2 & 0x08) o.left |= spc::L_RIGHT;
  if (b2 & 0x10) o.shared |= spc::S_PLUS;
  if (b2 & 0x20) o.shared |= spc::S_MINUS;
  if (b2 & 0x40) o.shared |= spc::S_L3;
  if (b2 & 0x80) o.shared |= spc::S_R3;
  if (b3 & 0x01) o.left |= spc::L_L;
  if (b3 & 0x02) o.right |= spc::B_R;
  if (b3 & 0x04) o.shared |= spc::S_HOME;
  const bool P = POSITIONAL != 0;
  if (b3 & 0x10) o.right |= P ? spc::B_B : spc::B_A;
  if (b3 & 0x20) o.right |= P ? spc::B_A : spc::B_B;
  if (b3 & 0x40) o.right |= P ? spc::B_Y : spc::B_X;
  if (b3 & 0x80) o.right |= P ? spc::B_X : spc::B_Y;
  if (r[4] * 100 > 30 * 255) o.left |= spc::L_ZL;
  if (r[5] * 100 > 30 * 255) o.right |= spc::B_ZR;
  auto ax = [&](int i) { return (uint16_t)((int16_t)(r[i] | (r[i + 1] << 8)) + 0x8000); };
  o.lx = mapAxis(ax(6), false);
  o.ly = mapAxis(ax(8), INVERT_LY);
  o.rx = mapAxis(ax(10), false);
  o.ry = mapAxis(ax(12), INVERT_RY);
}

static bool same(const spc::Input& a, const spc::Input& b) {
  return a.right == b.right && a.shared == b.shared && a.left == b.left &&
         a.lx == b.lx && a.ly == b.ly && a.rx == b.rx && a.ry == b.ry;
}

static void inputService(void) {
  static spc::Input last;
  static bool lastValid = false;
  spc::Input in;
  if (vdev.used && gHaveRaw) {
    if (gRaw[0] == 0x00 && gRaw[1] == 0x14) convertXbox(gRaw, in);   // Xbox 360 wired report (20 bytes, 00 14 ...)
    else convert(gRaw, in);                                           // the 15-byte stock layout from the capture
  }
  static bool wasDown = false;
  bool down = (in.right | in.left | in.shared) != 0;
  if (down && !wasDown) gActivity = true;                           // fresh press only
  wasDown = down;
#if AUTO_PAIR_LR
  // Change Grip/Order only registers a new controller while L+R is pressed: hold both for a while after the
  // Switch connects. Harmless otherwise (a brief L+R at first connect).
  if ((int32_t)(gLrUntil - millis()) > 0) { in.left |= spc::L_L; in.right |= spc::B_R; }
#endif
  if (!lastValid || !same(in, last)) { gCore.setInput(in); last = in; lastValid = true; }
}

// =====================================================================================
// Arduino entry. Core 0: Bluetooth (talks to the Switch). Core 1: USB host (talks to the dongle).
// =====================================================================================
void setup() {
  Serial.begin(115200);
  critical_section_init(&gCs);
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  uint8_t mac[6] = {0x7C, 0xBB, 0x8A, id.id[5], id.id[6], id.id[7]};
  gCore.init(mac);

  // PIO-USB takes fixed PIO/DMA numbers, so let it start before the Bluetooth chip claims its own
  for (uint32_t t = millis(); !gHostStarted && millis() - t < 3000;) delay(1);

  PicoBluetoothHID.setOpenedCB([](uint8_t, uint16_t, uint8_t* pkt, uint16_t) {
    bd_addr_t a;
    hid_subevent_connection_opened_get_bd_addr(pkt, a);
    addPeer(a);
    gBtOpened = true;
  });
  PicoBluetoothHID.setClosedCB([](uint8_t, uint16_t, uint8_t*, uint16_t) { gBtClosed = true; });
  startBluetooth();
  Serial.println("bt started - pair from Change Grip/Order");
}

void loop() {
  static uint32_t lastIn = 0, lastInfo = 0;
  static bool macSet = false;

  if (gBtOpened) { gBtOpened = false; gLrUntil = millis() + 10000; Serial.println("bt connected"); }
  if (gBtClosed) { gBtClosed = false; gCore.usbReset(); Serial.println("bt closed"); }

  uint32_t now = millis();
  if (now - lastInfo >= 2000) {                    // heartbeat (printed whether or not Bluetooth is connected)
    lastInfo = now;
    bd_addr_t a;
    gap_local_bd_addr(a);
    Serial.printf("bt=%d addr=%s | dongle=%d eps=%d xfers=%lu lastres=%d lastlen=%lu reports=%lu xbox=%d wake=%lu/%lu outres=%d | console sent=%lu lastid=0x%02lX ready=%d\n",
                  (int) PicoBluetoothHID.connected(), bd_addr_to_str(a), (int) vdev.used, (int) vdev.nep,
                  (unsigned long) gXferDone, gLastResult, (unsigned long) gLastLen, (unsigned long) gInCount,
                  (int) gXbox, (unsigned long) gWakeTries, (unsigned long) gOutDone, gOutRes,
                  (unsigned long) gOutCount, (unsigned long) gLastOutId, (int) gCore.isReady());
  }

#if RECONNECT
  if (!PicoBluetoothHID.connected()) {
    static uint32_t lastTry = 0;
    static uint8_t tries = 0;
    static bool loaded = false;
    if (gPageFailed) { gPageFailed = false; tries = 0; }              // refused/failed: more pages just block scanning, wait for the next press
    if (gActivity) { gActivity = false; if (now > 4000 && !tries) tries = 4; }   // fresh press: up to 4 tries, never in the first 4 s (pairing)
    if (tries && now - lastTry >= 2500) {
      lastTry = now; tries--;
      if (!loaded) { loadPeers(); loaded = true; }
      if (gNPeers) {
        BluetoothLock lock;
        uint16_t cid;
        uint8_t err = hid_device_connect(gPeers[gPeerIx], &cid);
        Serial.printf("reconnecting to %s -> %d (%d left)\n", bd_addr_to_str(gPeers[gPeerIx]), (int) err, (int) tries);
        if (err == ERROR_CODE_SUCCESS) gPeerIx = (gPeerIx + 1) % gNPeers;   // busy = last page still running
      } else { tries = 0; Serial.println("no saved Switch (flashing wipes pairing): pair from Change Grip/Order once, then power-cycle"); }
    }
  } else gActivity = false;
#endif
  if (!PicoBluetoothHID.connected()) { delay(5); return; }

  if (!macSet) {                                   // tell the Switch our real Bluetooth address in device info
    bd_addr_t a;
    gap_local_bd_addr(a);
    memcpy(gCore.mac, a, 6);
    macSet = true;
  }

  // 1) answer the console first (subcommands, SPI reads, ...). BT reports are 48 bytes after the ID.
  spc::Reply rp;
  int sent = 0;
  while (sent < 4 && gCore.popReply(rp)) {
    if (rp.id == 0x21) PicoBluetoothHID.send(rp.id, rp.d, 48);   // 0x81/0x80 USB-only replies are not sent over BT
    sent++;
  }

  // 2) stream input from the moment the Switch connects. The Switch waits for input reports before it starts its
  //    subcommands, so gating on "ready" (set by those subcommands) would deadlock - which is what happened before.
  now = millis();
  if (!sent && now - lastIn >= SEND_MS) {
    lastIn = now;
    uint8_t rep[63];
    gCore.buildInput(rep);
    PicoBluetoothHID.send(0x30, rep, 48);
  }
  delay(1);
}

void setup1() {                                   // core 1
  pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
  cfg.pin_dp = PIN_USB_HOST_DP;
  USBHost.configure_pio_usb(1, &cfg);
  USBHost.begin(1);
  gHostStarted = true;
}

void loop1() {                                    // core 1
  USBHost.task();                                 // must run continuously; never block here
#if WAKE_DONGLE
  wakeService();
#endif
  rumbleService();
  inputService();
}
