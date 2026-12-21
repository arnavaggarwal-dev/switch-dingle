// Switch Pro Controller handshake: switchpro_core.h, adapted from GP2040-CE (MIT license).
#include "pio_usb.h"
#include "Adafruit_TinyUSB.h"
#include "host/usbh_pvt.h"
#include "pico/critical_section.h"
#include "pico/unique_id.h"

#define SWITCH_MODE 1   //disables srl monitor?

// handshake engine. lock macros go before the include, core uses them
static critical_section_t gCs;
#define SPC_LOCK()   critical_section_enter_blocking(&gCs)
#define SPC_UNLOCK() critical_section_exit(&gCs)
#include "switchpro_core.h"
#include "pro_desc.h"
static spc::Core gCore;
static Adafruit_USBD_HID proHid;   // hid iface the switch talks to
bool is_bb = true;
//my bb has pins on 16/17, pcb is 18/19
static uint8_t dongle_addr = 0;     // dongle's address
static uint8_t in_end  = 0x84;     // IN endpoint (0x84)
static uint8_t out_end = 0x05;     // OUT endpoint (0x05)
static uint8_t inBuf[64];
static volatile bool reportedto = false;
static uint8_t wakeBuf[3] = {0x01, 0x03, 0x06};   //bytes the xbox driver sends to dongle to enable xbox mode on 8bitdo dongle
static volatile bool dongle_ready = false;        
static volatile bool got_report = false;  
static uint32_t last_wake = 0;                     // time of the last wake attempt

Adafruit_USBH_Host USBHost;

static bool v_init(void)   { return true; }
static bool v_deinit(void) { return true; }

#if SWITCH_MODE
// switch sent us something (handshake, rumble) -> pass to core
static void onSetReport(uint8_t report_id, hid_report_type_t, uint8_t const* buffer, uint16_t bufsize) {
  if (report_id == 0) {                              // from OUT endpoint, id is first byte
    if (bufsize < 1) return;
    gCore.onOutput(buffer[0], buffer + 1, bufsize - 1, millis());
  } else {                                           // from control channel, id given separately
    gCore.onOutput(report_id, buffer, bufsize, millis());
  }
}

extern "C" void TinyUSB_Device_Init(uint8_t rhport) {//basically tell the switch what it wants to hear
  critical_section_init(&gCs);
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  uint8_t mac[6] = {0x7C, 0xBB, 0x8A, id.id[5], id.id[6], id.id[7]};   // fake but stable mac
  gCore.init(mac);

  auto& usb =TinyUSBDevice;
  usb.clearConfiguration (); //clears default config, duh
  usb.setID(0x057e, 0x2009); //set vendor id
  usb.setVersion(0x0200); //becum usb 2.0, will be used in cut cable in pcb
  usb.setDeviceVersion(0x0210);                    // same as real pro con
  TinyUSBDevice.setManufacturerDescriptor("Nintendo Co., Ltd.");
  TinyUSBDevice.setProductDescriptor("Pro Controller");
  TinyUSBDevice.setSerialDescriptor("000000000001");
  TinyUSBDevice.setConfigurationMaxPower(500);
  proHid.setPollInterval(8);                       // switch polls every 8 ms
  proHid.enableOutEndpoint(true);                  // switch sends us rmble here
  proHid.setReportDescriptor(PRO_DESC, sizeof(PRO_DESC));
  proHid.setReportCallback(nullptr, onSetReport);  // switch msgs -> onSetReport
  proHid.begin();

  TinyUSB_Port_InitDevice(rhport);  //init device 
}
#endif

static uint16_t v_open(uint8_t rhport, uint8_t daddr, const tusb_desc_interface_t* itf, uint16_t max_len) {
  if (itf->bInterfaceClass != 0xFF) return 0; //reject non vendr iterfaces.
  dongle_addr = daddr;
  uint16_t len = 0;
  const uint8_t* p = (const uint8_t*) itf;
  len += p[0];
  p += p[0];
  while (len < max_len) {
    if (p[1] == TUSB_DESC_INTERFACE) break;
    if (p[1] == TUSB_DESC_ENDPOINT) {
      tuh_edpt_open(daddr, (const tusb_desc_endpoint_t*) p);
    }
    len += p[0];
    p   += p[0];
  }
  return len;
}

static void startRead(void) {
  if (usbh_edpt_claim(dongle_addr, in_end)) {
    if (!usbh_edpt_xfer(dongle_addr, in_end, inBuf, 20)) usbh_edpt_release(dongle_addr, in_end);
  }

}

static void sendWake(void) {
  if (usbh_edpt_claim(dongle_addr, out_end)) {
    if (!usbh_edpt_xfer(dongle_addr, out_end, wakeBuf, 3)) usbh_edpt_release(dongle_addr, out_end);
  }
}

// rumble: switch gives 0..100, dongle wants xbox motor packet
#define RUMBLE_GAIN 150     // % boost, pad motors are weak
#define RUMBLE_MIN  12      // min nonzero %
#define RUMBLE_SELFTEST 0   // 1 = hold LB+RB to buzz directly (debug), 0 for final

static uint8_t rumbleBuf[8];   // global, must live during transfer

// packet: 00 08 00 L R 00 00 00
static bool sendRumble(uint8_t left, uint8_t right) {
  if (!usbh_edpt_claim(dongle_addr, out_end)) return false;   // busy, retry next pass
  rumbleBuf[0] = 0x00; rumbleBuf[1] = 0x08; rumbleBuf[2] = 0x00;
  rumbleBuf[3] = left;  rumbleBuf[4] = right;
  rumbleBuf[5] = 0x00;  rumbleBuf[6] = 0x00; rumbleBuf[7] = 0x00;
  if (!usbh_edpt_xfer(dongle_addr, out_end, rumbleBuf, 8)) { usbh_edpt_release(dongle_addr, out_end); return false; }
  return true;
}

static uint8_t shape(uint8_t v) {                 // 0..100 -> 0..255
  if (!v) return 0;
  int x = v * RUMBLE_GAIN / 100;
  if (x < RUMBLE_MIN) x = RUMBLE_MIN;
  if (x > 100) x = 100;
  return (uint8_t)(x * 255 / 100);
}

static void rumbleService(void) {                 // every loop1 pass
  static uint8_t lastL = 0, lastR = 0;
  static uint32_t lastSend = 0;
  if (!(dongle_ready && got_report)) { lastL = lastR = 0; return; }   // no dongle
  uint32_t now = millis();
  uint8_t l, r;
  gCore.getRumble(l, r, now);                      // 0 if switch stopped asking
  uint8_t L = shape(l), R = shape(r);
#if RUMBLE_SELFTEST
  if ((inBuf[3] & 0x03) == 0x03) { L = 200; R = 200; }   // LB+RB = buzz, skips switch
#endif
  bool changed = (L != lastL) || (R != lastR);
  uint32_t since = now - lastSend;
  // send on change (12 ms min), resend every 250 ms while on so it doesnt time out
  if ((changed && since >= 12) || (!changed && (L | R) && since >= 250)) {
    if (sendRumble(L, R)) { lastL = L; lastR = R; lastSend = now; }
  }
}

static bool v_set_config(uint8_t daddr, uint8_t itf_num) {
  startRead();
  dongle_ready = true;
  last_wake = millis();
  usbh_driver_set_config_complete(daddr, itf_num);
  return true;
}

// dongle report (xbox layout) -> switch state
#define POSITIONAL     1    // 1 = by position (xbox A -> switch B), 0 = by label
#define TRIG_PCT       30   // % pull for ZL/ZR
#define STICK_DEADZONE 10

// stick int16 -> 12 bit, centre 2048, deadzone
static uint16_t mapAxis(int16_t raw) {
  int d = raw >> 4;                                  // -2048..2047
  const int dz = 2048 * STICK_DEADZONE / 100;
  if (d > -dz && d < dz) d = 0;
  else if (d > 0) d = (d - dz) * 2047 / (2047 - dz);
  else d = (d + dz) * 2048 / (2048 - dz);
  int o = d * spc::STICK_RANGE / 2048 + spc::STICK_CENTER;
  if (o < 0) o = 0;
  if (o > 4095) o = 4095;
  return (uint16_t) o;
}

static void updateInput(const uint8_t* r) {
  spc::Input o;                                      // neutral
  const uint8_t b2 = r[2], b3 = r[3];
  // byte 2: up down left right start back L3 R3
  if (b2 & 0x01) o.left   |= spc::L_UP;
  if (b2 & 0x02) o.left   |= spc::L_DOWN;
  if (b2 & 0x04) o.left   |= spc::L_LEFT;
  if (b2 & 0x08) o.left   |= spc::L_RIGHT;
  if (b2 & 0x10) o.shared |= spc::S_PLUS;            // Start
  if (b2 & 0x20) o.shared |= spc::S_MINUS;           // Back
  if (b2 & 0x40) o.shared |= spc::S_L3;
  if (b2 & 0x80) o.shared |= spc::S_R3;
  // byte 3: LB RB guide - A B X Y
  if (b3 & 0x01) o.left   |= spc::L_L;
  if (b3 & 0x02) o.right  |= spc::B_R;
  if (b3 & 0x04) o.shared |= spc::S_HOME;            // Guide
#if POSITIONAL
  if (b3 & 0x10) o.right |= spc::B_B;                // A (bottom)
  if (b3 & 0x20) o.right |= spc::B_A;                // B (right)
  if (b3 & 0x40) o.right |= spc::B_Y;                // X (left)
  if (b3 & 0x80) o.right |= spc::B_X;                // Y (top)
#else
  if (b3 & 0x10) o.right |= spc::B_A;
  if (b3 & 0x20) o.right |= spc::B_B;
  if (b3 & 0x40) o.right |= spc::B_X;
  if (b3 & 0x80) o.right |= spc::B_Y;
#endif
  // triggers -> ZL/ZR
  if (r[4] * 100 > TRIG_PCT * 255) o.left  |= spc::L_ZL;
  if (r[5] * 100 > TRIG_PCT * 255) o.right |= spc::B_ZR;
  // sticks: int16 LE, up = positive (same as switch, no flip)
  o.lx = mapAxis((int16_t)(r[6]  | (r[7]  << 8)));
  o.ly = mapAxis((int16_t)(r[8]  | (r[9]  << 8)));
  o.rx = mapAxis((int16_t)(r[10] | (r[11] << 8)));
  o.ry = mapAxis((int16_t)(r[12] | (r[13] << 8)));
  gCore.setInput(o);                                 // give state to core
}

static volatile uint32_t n_ok = 0, n_bad = 0, n_len = 0, n_wake = 0;   // test build counters

static bool v_xfer_cb(uint8_t daddr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred) {
  if (ep_addr == in_end) {
    if (result == XFER_RESULT_SUCCESS) {
      n_ok++; n_len = xferred;
      if (xferred > 0) reportedto = true;
      // 0 length isnt a report, only 14+ bytes stops the wake retries
      if (xferred >= 14) got_report = true;
      // real report starts 00 14, ignore anything else
      // convert before next read overwrites inBuf
      if (xferred >= 14 && inBuf[0] == 0x00 && inBuf[1] == 0x14) updateInput(inBuf);
    } else {
      n_bad++;
    }
    startRead();
  } //now runs after sending wake buffer word

  return true;
}

static void v_close(uint8_t daddr) {
  dongle_addr = 0; dongle_ready = false; got_report = false;
  gCore.setInput(spc::Input());                      // dongle gone, release all
}

static const usbh_class_driver_t vendorDriver = { "DONGLE", v_init, v_deinit, v_open, v_set_config, v_xfer_cb, v_close };

const usbh_class_driver_t* usbh_app_driver_get_cb(uint8_t* driver_count) {
  *driver_count = 1;
  return &vendorDriver;
}

void setup() {
  #if !SWITCH_MODE
    critical_section_init(&gCs);   // switch mode does it in TinyUSB_Device_Init, without it setInput locks up
    Serial.begin(115200); //serial monitor
  #endif
}

void setup1() { // runs on the other cpu core
  int pinplus; //swapped pinsetting here since race condition when on core 1
  if (is_bb) {
    pinplus = 16;
  } else {
    pinplus = 18;
  }

  pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
  cfg.pin_dp = pinplus;                // D- is automatically the next pin
  USBHost.configure_pio_usb(1, &cfg);  // port 1 = dongle
  USBHost.begin(1);                    // start the host
}

#if SWITCH_MODE
void loop() {                                   // core 0, talks to switch
  static uint32_t lastIn = 0;
  static bool wasMounted = false, identSent = false;

  bool m = TinyUSBDevice.mounted();             // switch connected?
  if (!m) {
    if (wasMounted) { gCore.usbReset(); identSent = false; }
    wasMounted = false;
    delay(2);
    return;
  }
  wasMounted = true;
  if (!proHid.ready()) { delay(1); return; }    // wait for endpoint

  if (!identSent) { gCore.queueIdentify(); identSent = true; }   // hello once

  // 1) answer switch first (handshake)
  int sent = 0;
  spc::Reply rp;
  while (sent < 4 && gCore.popReply(rp)) {
    for (int t = 0; t < 5 && !proHid.sendReport(rp.id, rp.d, 63); t++) delay(1);
    sent++;
  }

  // 2) then send input every 8 ms once handshake done
  uint32_t now = micros();
  if (!sent && gCore.isReady() && (uint32_t)(now - lastIn) >= 8000) {
    lastIn = now;
    uint8_t rep[63];
    gCore.buildInput(rep);
    proHid.sendReport(0x30, rep, 63);
  }
  delay(1);
}
#else
void loop() {                                   // test build, prints reports
  static uint8_t shown[20];
  static uint32_t lastBeat = 0;
  if (reportedto) {
    reportedto = false;
    uint8_t snap[20];
    memcpy(snap, inBuf, 20);
    if (memcmp(snap, shown, 20) != 0) {         // only if changed
      memcpy(shown, snap, 20);
      Serial.printf("len=%lu: ", (unsigned long) n_len);
      for (int i = 0; i < 20; i++) Serial.printf("%02x ", snap[i]);
      Serial.println();
    }
  }
  if (millis() - lastBeat >= 2000) {            // heartbeat
    lastBeat = millis();
    Serial.printf("[ready=%d got=%d ok=%lu bad=%lu lastlen=%lu wakes=%lu]\n",
                  dongle_ready, got_report, (unsigned long) n_ok, (unsigned long) n_bad,
                  (unsigned long) n_len, (unsigned long) n_wake);
  }
}
#endif

void loop1() {
  USBHost.task();
  rumbleService();
  if (dongle_ready && !got_report && millis() - last_wake > 1000) {//sanity check got report stoops constant wakes
    last_wake = millis();
    n_wake++;
    sendWake(); //wake dongle finally | edit:IT FUCKING WOOOOOROROROORORORORKKKKKKKSKSKSKKSKS
  } 
}

#if !SWITCH_MODE
void tuh_mount_cb(uint8_t daddr) { Serial.println("device plugged in"); }
void tuh_umount_cb(uint8_t daddr) { Serial.println("device removed"); }
#endif