/*
 * Nintendo Switch Pro Controller USB protocol core (hardware independent).
 *
 * Protocol behaviour and flash data are taken from GP2040-CE's SwitchProDriver
 * (MIT, Copyright (c) 2021 Jason Skuby / 2024 OpenStickCommunity), which is known to be
 * accepted by real Switch consoles. Rumble decoding uses the amplitude table from
 * dekuNukem/Nintendo_Switch_Reverse_Engineering (rumble_data_table.md).
 *
 * Nothing in here touches USB or Bluetooth, so it is unit-tested on a PC (tests/test_core.cpp).
 *
 * Conventions: onOutput() receives the report ID and the bytes AFTER the ID (up to 63 bytes).
 * Replies are returned through popReply() as {id, 63 payload bytes}; send them with
 * SendReport(id, payload, 63).
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#ifndef SPC_LOCK
#define SPC_LOCK()
#define SPC_UNLOCK()
#endif

namespace spc {

struct Reply { uint8_t id; uint8_t d[63]; };

// Controller state in Switch wire format
struct Input {
  uint8_t right = 0;     // Y X B A SR SL R ZR
  uint8_t shared = 0;    // - + R3 L3 Home Capture
  uint8_t left = 0;      // Down Up Right Left SR SL L ZL
  uint16_t lx = 2048, ly = 2048, rx = 2048, ry = 2048;   // 12 bit, Y up = high
};

enum : uint8_t { B_Y = 0x01, B_X = 0x02, B_B = 0x04, B_A = 0x08, B_R = 0x40, B_ZR = 0x80 };
enum : uint8_t { S_MINUS = 0x01, S_PLUS = 0x02, S_R3 = 0x04, S_L3 = 0x08, S_HOME = 0x10, S_CAP = 0x20, S_GRIP = 0x80 };
enum : uint8_t { L_DOWN = 0x01, L_UP = 0x02, L_RIGHT = 0x04, L_LEFT = 0x08, L_L = 0x40, L_ZL = 0x80 };

// Stick calibration advertised in the flash data below: centre 2048, +/-1700 (0x6A4)
static const int STICK_CENTER = 2048;
static const int STICK_RANGE = 1700;

// 0x6000.. factory configuration (GP2040-CE, 0x100 bytes defined, remainder zero)
static const uint8_t FACTORY[0x200] = {
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x03,0xA0,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0x02,0xFF,0xFF,0xFF,0xFF,0xE3,0xFF,0x39,0xFF,
  0xED,0x01,0x00,0x40,0x00,0x40,0x00,0x40,0x09,0x00,0xEA,0xFF,
  0xA1,0xFF,0x3B,0x34,0x3B,0x34,0x3B,0x34,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xA4,0x46,0x6A,0x00,0x08,0x80,0xA4,0x46,0x6A,0x00,0x08,
  0x80,0xA4,0x46,0x6A,0xA4,0x46,0x6A,0xFF,0x1B,0x1B,0x1D,0xFF,
  0xFF,0xFF,0xEC,0x00,0x8C,0xEC,0x00,0x8C,0x01,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x50,0xFD,0x00,0x00,
  0xC6,0x0F,0x0F,0x30,0x61,0xAE,0x90,0xD9,0xD4,0x14,0x54,0x41,
  0x15,0x54,0xC7,0x79,0x9C,0x33,0x36,0x63,0x0F,0x30,0x61,0xAE,
  0x90,0xD9,0xD4,0x14,0x54,0x41,0x15,0x54,0xC7,0x79,0x9C,0x33,
  0x36,0x63,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00
};

// 0x8000.. user calibration (GP2040-CE)
static const uint8_t USERCAL[0x3F] = {
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0xFF,0xB2,0xA1,0xA4,0x46,0x6A,0x00,0x08,0x80,
  0xA4,0x46,0x6A,0xB2,0xA1,0x00,0x08,0x80,0xA4,0x46,0x6A,0xA4,
  0x46,0x6A,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
  0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00
};

// Switch HD-rumble amplitude steps 0..100 -> 0..65535 (dekuNukem rumble_data_table.md)
static const uint16_t AMP[101] = {
  0,514,775,921,1096,1303,1550,1843,2192,2606,3100,3686,
  4383,5213,6199,7372,7698,8039,8395,8767,9155,9560,9984,10426,
  10887,11369,11873,12398,12947,13520,14119,14744,15067,15397,15734,16079,
  16431,16790,17158,17534,17918,18310,18711,19121,19540,19967,20405,20851,
  21308,21775,22251,22739,23236,23745,24265,24797,25340,25894,26462,27041,
  27633,28238,28856,29488,30134,30794,31468,32157,32861,33581,34316,35068,
  35836,36620,37422,38242,39079,39935,40809,41703,42616,43549,44503,45477,
  46473,47491,48531,49593,50679,51789,52923,54082,55266,56476,57713,58977,
  60268,61588,62936,64315,65535
};

// Decode one 4-byte HD-rumble sample to 0..100 (strongest of the high- and low-band amplitude)
inline uint8_t rumbleDecode(const uint8_t* d) {
  int hf = (d[1] & 0xFE) >> 1;                       // high band amplitude code = even value 0..0xC8
  int lf = 0;
  if (d[3] >= 0x40) lf = (d[3] - 0x40) * 2 + ((d[2] >> 7) & 1);   // low band: 0x40.. plus bit 15 in d[2]
  if (hf > 100) hf = 100;
  if (lf > 100) lf = 100;
  uint32_t a = AMP[hf] > AMP[lf] ? AMP[hf] : AMP[lf];
  return (uint8_t)((a * 100u + 32767u) / 65535u);
}

inline void spiRead(uint8_t* dest, uint32_t address, uint8_t size) {
  uint32_t bank = address & 0xFFFFFF00u, off = address & 0xFFu;
  if (bank == 0x6000 && off + size <= sizeof(FACTORY)) memcpy(dest, FACTORY + off, size);
  else if (bank == 0x8000 && off + size <= sizeof(USERCAL)) memcpy(dest, USERCAL + off, size);
  else memset(dest, 0xFF, size);
}

struct Core {
  uint8_t mac[6] = {0x7C, 0xBB, 0x8A, 0x00, 0x00, 0x01};
  Input in;
  bool ready = false;
  uint8_t counter = 0;
  uint8_t playerLights = 0, inputMode = 0x30;
  bool imuOn = false, vibOn = false;

  Reply q[16];
  uint8_t qh = 0, qt = 0;

  uint8_t rumL = 0, rumR = 0;
  uint32_t rumStamp = 0;
  bool rumSeen = false;

  void init(const uint8_t m[6]) {
    memcpy(mac, m, 6);
    in = Input();
    ready = false; counter = 0; playerLights = 0; inputMode = 0x30; imuOn = vibOn = false;
    qh = qt = 0; rumL = rumR = 0; rumSeen = false;
  }
  void usbReset() {   // call when the host disconnects / re-enumerates
    SPC_LOCK(); ready = false; qh = qt = 0; SPC_UNLOCK();
  }

  void setInput(const Input& i) { SPC_LOCK(); in = i; SPC_UNLOCK(); }
  bool isReady() { return ready; }

  // ---- reply queue ----
  void push(const uint8_t* rep64) {     // rep64[0] = report ID
    SPC_LOCK();
    uint8_t n = (qh + 1) & 15;
    if (n != qt) { q[qh].id = rep64[0]; memcpy(q[qh].d, rep64 + 1, 63); qh = n; }
    SPC_UNLOCK();
  }
  bool popReply(Reply& r) {
    bool ok = false;
    SPC_LOCK();
    if (qt != qh) { r = q[qt]; qt = (qt + 1) & 15; ok = true; }
    SPC_UNLOCK();
    return ok;
  }

  // ---- input state serialisation: 10 bytes (battery/conn, 3 button bytes, 2x3 stick bytes) ----
  void stateBytes(uint8_t* o) {
    Input s; SPC_LOCK(); s = in; SPC_UNLOCK();
    o[0] = 0x80;                         // battery full, connection 0 (GP2040-CE)
    o[1] = s.right;
    o[2] = s.shared | S_GRIP;            // "charging grip" bit set, as GP2040-CE does for the Pro Controller
    o[3] = s.left;
    o[4] = s.lx & 0xFF; o[5] = ((s.lx >> 8) & 0x0F) | ((s.ly & 0x0F) << 4); o[6] = (s.ly >> 4) & 0xFF;
    o[7] = s.rx & 0xFF; o[8] = ((s.rx >> 8) & 0x0F) | ((s.ry & 0x0F) << 4); o[9] = (s.ry >> 4) & 0xFF;
  }

  // 0x30 full input report: out63 = payload after the report ID
  void buildInput(uint8_t* out63) {
    uint8_t rep[64] = {0};
    rep[0] = 0x30;
    rep[1] = counter++;
    stateBytes(rep + 2);
    rep[12] = 0x09;                      // vibrator report byte (GP2040-CE)
    memcpy(out63, rep + 1, 63);
  }

  void queueIdentify() {
    uint8_t rep[64] = {0};
    rep[0] = 0x81; rep[1] = 0x01; rep[2] = 0x00; rep[3] = 0x03;
    for (int i = 0; i < 6; i++) rep[4 + i] = mac[5 - i];
    push(rep);
  }

  // ---- host -> device ----
  void onOutput(uint8_t id, const uint8_t* b, size_t n, uint32_t nowMs) {
    uint8_t rd[64] = {0};                 // rd[0] = report ID, as in GP2040-CE's set_report()
    rd[0] = id;
    if (n > 63) n = 63;
    if (n) memcpy(rd + 1, b, n);
    size_t len = n + 1;

    if (id == 0x80) { config(rd, len); return; }
    if (id == 0x01 || id == 0x10) {
      if (len >= 10) {
        uint8_t l = rumbleDecode(rd + 2), r = rumbleDecode(rd + 6);
        SPC_LOCK(); rumL = l; rumR = r; rumStamp = nowMs; rumSeen = true; SPC_UNLOCK();
      }
      if (id == 0x01) subcommand(rd, len);
    }
  }

  // Current rumble strength 0..100 per side; falls back to 0 if the console stopped updating it.
  void getRumble(uint8_t& l, uint8_t& r, uint32_t nowMs) {
    SPC_LOCK();
    l = rumL; r = rumR;
    if (!rumSeen || (uint32_t)(nowMs - rumStamp) > 1500) { l = r = 0; }
    SPC_UNLOCK();
  }

  void config(const uint8_t* rd, size_t len) {
    if (len < 2) return;
    uint8_t sub = rd[1];
    uint8_t rep[64] = {0};
    switch (sub) {
      case 0x01: queueIdentify(); break;
      case 0x02: rep[0] = 0x81; rep[1] = 0x02; push(rep); break;
      case 0x03: rep[0] = 0x81; rep[1] = 0x03; push(rep); break;
      case 0x04: ready = true; break;          // "force USB HID mode": no reply, input stream starts
      default: break;                          // 0x05 etc.: nothing to do
    }
  }

  void subcommand(const uint8_t* rd, size_t len) {
    if (len < 11) return;
    uint8_t cmd = rd[10];
    uint8_t rep[64] = {0};
    rep[0] = 0x21;
    rep[1] = counter++;
    stateBytes(rep + 2);
    rep[12] = 0;

    switch (cmd) {
      case 0x00: rep[13] = 0x80; rep[14] = cmd; rep[15] = 0x03; break;               // get controller state
      case 0x01: rep[13] = 0x81; rep[14] = cmd; rep[15] = 0x03; break;               // bluetooth pairing
      case 0x02: {                                                                   // device info
        rep[13] = 0x82; rep[14] = 0x02;
        rep[15] = 0x04; rep[16] = 0x91; rep[17] = 0x03; rep[18] = 0x02;              // fw 4.91, Pro Controller
        memcpy(&rep[19], mac, 6);
        rep[25] = 0x01; rep[26] = 0x02;
        break;
      }
      case 0x03:                                                                     // set input report mode
        inputMode = rd[11];
        rep[13] = 0x80; rep[14] = 0x03; rep[15] = inputMode;
        ready = true;
        break;
      case 0x04: rep[13] = 0x83; rep[14] = 0x04; break;                              // trigger buttons elapsed time
      case 0x08: rep[13] = 0x80; rep[14] = cmd; break;                               // shipment low power
      case 0x10: {                                                                   // SPI flash read
        if (len < 16 || rd[15] > sizeof(rep) - 20) return;
        uint32_t addr = ((uint32_t)rd[14] << 24) | ((uint32_t)rd[13] << 16) | ((uint32_t)rd[12] << 8) | rd[11];
        uint8_t size = rd[15];
        rep[13] = 0x90; rep[14] = rd[10];
        rep[15] = rd[11]; rep[16] = rd[12]; rep[17] = rd[13]; rep[18] = rd[14]; rep[19] = rd[15];
        spiRead(&rep[20], addr, size);
        break;
      }
      case 0x21: rep[13] = 0x80; rep[14] = cmd; break;                               // NFC/IR config
      case 0x22: rep[13] = 0x80; rep[14] = cmd; break;                               // NFC/IR state
      case 0x30: playerLights = rd[11]; rep[13] = 0x80; rep[14] = cmd; break;        // set player lights
      case 0x31: rep[13] = 0xB0; rep[14] = cmd; rep[15] = playerLights; break;       // get player lights
      case 0x33: rep[13] = 0x80; rep[14] = cmd; rep[15] = 0x03; break;
      case 0x38: rep[13] = 0x80; rep[14] = cmd; rep[15] = 0x00; break;               // home light
      case 0x40: imuOn = rd[11]; rep[13] = 0x80; rep[14] = cmd; rep[15] = 0x00; break;
      case 0x41: rep[13] = 0x80; rep[14] = cmd; break;                               // IMU sensitivity
      case 0x43: rep[13] = 0xC0; rep[14] = cmd; rep[15] = rd[11]; rep[16] = rd[12]; break;  // read IMU
      case 0x48: vibOn = rd[11]; rep[13] = 0x80; rep[14] = cmd; rep[15] = 0x00; break;      // enable vibration
      case 0x50: rep[13] = 0xD0; rep[14] = 0x50; rep[15] = 0x83; rep[16] = 0x06; break;     // voltage
      default:   rep[13] = 0x80; rep[14] = cmd; rep[15] = 0x03; break;
    }
    push(rep);
  }
};

}  // namespace spc
