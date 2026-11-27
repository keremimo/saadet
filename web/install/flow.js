// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
// Portions Copyright (C) 2026 Charles Vestal
//
// The installer's decisions, without the page: what a connected FM-1 or SMK-37 is running, what an install will do, how
// far it has got, and what a failure leaves behind. progressModel() follows fm1-base's installer.html.

import { ufwEntries } from "./fm1pkg.js";
import { MBOOT_SMK } from "./mboot.js";
import { PORT_NAMES, livePorts, usualName } from "./fm1ports.js";

export const IS_OTA = (id) => /^ota-/i.test(id.model);
// port names asked besides fm1-base's usual ones (fm1ota.js setNames): Saadet's own on the SMK-37 ("Saadet Elite
// SMK-37") and M-VAVE's SMK-37 firmware's ("SMK-37 Elite Midi", "MKE-P37 MIDI", "Starrykey")
export const PORTS = ["saadet", "smk", "elite", "mke-p37", "starry"];
const OPEN_RE = /^FM1_(OFFICIAL_OPEN|COMMUNITY_\d+)$/;

// the model an identity names, an update loader's without "ota-": "SMK-37 Elite_016" -> "SMK-37 Elite"
export const modelOf = (id) => id.model.replace(/^ota-/i, "");

// "FM-1_9010200" -> "1.2", "FM-1_9010203" -> "1.2.3" (fm1-base tools/build.py: the prefix, then XXYYZZ). An SMK-37's
// (short) ends in three digits at most, for compatibility: _9, then X and Y ("SMK-37 Elite_910" -> "1.0", for 1.0.x)
export function releaseVersion(product, prefix = "FM-1_9", short = false) {
  if (!product.startsWith(prefix)) return null;
  const m = (short ? /^(\d)(\d)()$/ : /^(\d\d)(\d\d)(\d\d)$/).exec(product.slice(prefix.length));
  if (!m) return null;
  const [x, y, z] = m.slice(1).map(Number);
  return z ? `${x}.${y}.${z}` : `${x}.${y}`;
}

// a connected device, from its identity, the packages this page has ({ model: product }) and, for one in update
// mode, its answer to m-bootloader's command 0x12 (mboot.js askInfo; null for none): { kind, model, version }
//   mboot    m-bootloader's MIDI mode, or its RAM stage (stage: true), which installs the package itself; version is
//            m-bootloader's ("2.2-64f7c9c"), jedec its flash's ID. It names every SMK-37 a Pro, so an SMK-37's model
//            is the player's to say: choose lists the SMK-37 models this page has a package for, and model is null
//   loader   in update mode: an install waits to be finished (an FM-1's whatever its loader; an SMK-37's only in
//            fm1-base's own loader, "ota-SMK-37 Elite_900": its layout check is what keeps the package on its model)
//   vendor   an SMK-37 in M-VAVE's update mode: M-VAVE's updater finishes it, never this page
//   this     the version this page installs
//   saadet   another Saadet release; dev: a development build (MODEL_900)
//   stock    M-VAVE's own firmware (version: "V16"); open: M-VAVE's Open firmware (must go back to stock first)
//   other    another firmware for that model; model: a model this page has no package for
export function describeDevice(id, products, info = null) {
  if (!id) return { kind: "none" };
  const model = modelOf(id);
  if (IS_OTA(id) && info) {
    const mb = { kind: "mboot", version: info.version, stage: info.kind === "stage", jedec: info.jedec };
    if (model === "FM-1") return products["FM-1"] ? { ...mb, model } : { kind: "model", model, text: id.text };
    const choose = MBOOT_SMK.filter((m) => products[m]);
    return choose.length ? { ...mb, model: null, choose } : { kind: "model", model, text: id.text };
  }
  if (IS_OTA(id)) {
    if (model === "FM-1" || !products[model]) return { kind: "loader", model: "FM-1" };
    return id.text === `ota-${model}_900` ? { kind: "loader", model } : { kind: "vendor", model, text: id.text };
  }
  if (id.open || OPEN_RE.test(id.text)) return { kind: "open", model: "FM-1" };
  const product = products[model];
  if (!product) return { kind: "model", model, text: id.text };
  const prefix = model + "_9", tail = id.text.slice(model.length);
  const short = model !== "FM-1";
  if (id.text === product) return { kind: "this", model, version: releaseVersion(product, prefix, short) };
  if (tail === "_900") return { kind: "dev", model };
  const v = releaseVersion(id.text, prefix, short);
  if (v) return { kind: "saadet", model, version: v };
  if (/^_0\d\d$/.test(tail) && tail !== "_099") return { kind: "stock", model, version: "V" + parseInt(tail.slice(1), 10) };
  return { kind: "other", model, text: id.text };
}

// what pressing Install does for a device: { firmware, resume, mboot, boot } or null (nothing to do). mboot: m-bootloader's
// MIDI mode writes the firmware itself (no step 1); m-bootloader follows through the firmware it restarts into
export function planFor(kind, wantBoot) {
  if (kind === "mboot") return { firmware: true, resume: false, mboot: true, boot: wantBoot };
  if (kind === "loader") return { firmware: true, resume: true, boot: wantBoot };
  if (kind === "this") return wantBoot ? { firmware: false, resume: false, boot: true } : { firmware: true, resume: false, boot: false };
  if (kind === "open" || kind === "model" || kind === "vendor" || kind === "none") return null;
  return { firmware: true, resume: false, boot: wantBoot };
}

// the bytes the device reads, for the bar. Step 1 (the running firmware): the UFW header, the loader's head twice,
// its body. Step 2 (the loader): the header, the chip-key check, the whole flash.bin (checked before anything is
// erased), then the app area again as it writes it. A resume has step 2 only. Without a readable flash.bin entry
// the whole image stands for it. m-bootloader's MIDI mode (mboot) reads as step 2 does in one transfer: its check is
// the header, the chip key and all of flash.bin (nothing is erased until then), its write the app area again
export function progressModel(image, resume = false, mboot = false) {
  let ent = {};
  try { ent = ufwEntries(image); } catch (_) { /* not a UFW image */ }
  const fl = ent[0], ldr = ent[100];
  const flen = fl && fl.len > 0x4000 && fl.len <= 0x100000 ? fl.len : image.length;
  const check = mboot ? 0x400 + 0x20 + flen
    : resume ? 0 : 0x400 + 0x400 + (ldr && ldr.len > 0x20 && ldr.len < image.length ? ldr.len - 0x20 : 0);
  const write = mboot ? Math.max(0, flen - 0x4000) : 0x400 + 0x20 + flen + Math.max(0, flen - 0x4000);
  const total = check + write;
  return {
    check, write, total,
    verify: (b) => (Math.min(b, check) / total) * 100,
    writing: (b) => Math.min(99, ((check + Math.min(b, write)) / total) * 100),
  };
}

// minutes and seconds left at the rate so far, or null while it is too early to say
export function remaining(done, total, ms) {
  if (done < total * 0.04 || ms < 3000) return null;
  return Math.max(0, Math.round(((total - done) / done) * ms / 1000));
}

// what a failure leaves: "safe" (nothing written), "paused" (in update mode: resume), "restart" (written; the FM-1
// did not come back as expected), "partial" (the firmware installed, m-bootloader not), "mboot" (stopped in
// m-bootloader's MIDI mode: it answers again, and opens again by itself at power-on if anything was written).
// The phases: "start", "staged" (step 1 done), "mboot" (MIDI mode's transfer), "written" (MIDI mode finished and
// restarted), "done", "boot"
export function afterFailure(code, phase) {
  if (phase === "mboot") return "mboot";
  if (phase === "written") return "restart";
  if (phase === "boot") return code === "noreturn" ? "restart" : "partial";
  if (phase === "done") return "restart";
  if (phase === "staged") return code === "noreturn" || code === "mismatch" ? "restart" : "paused";
  return "safe";
}

// Why Find device found nothing, from the ports Web MIDI lists (issue #6): { code, ports, names }.
//  "noport": no port with a usual name, so the unit's MIDI port is not there at all (a charging-only cable, the unit
//            off, or the computer did not start its USB device; on Windows, Device Manager shows it with a warning)
//  "inuse": one is there, but it would not open or stays pending: another app holds it (Windows' legacy MIDI lets one
//           app at a time open a port); ports names them
//  "notfound": there and open, and nothing answered
// names: every port listed, as "in: A, B; out: C", for a report. A port this opened is closed again, so the check
// never holds it from the app the user is told to use.
export async function whyNotFound(access, names = [...PORT_NAMES, ...PORTS]) {
  const ins = livePorts(access.inputs), outs = livePorts(access.outputs);
  const list = (ps) => ps.map((p) => p.name || "?").join(", ") || "none";
  const all = `in: ${list(ins)}; out: ${list(outs)}`;
  const ours = [...ins, ...outs].filter((p) => usualName(p.name, names));
  if (!ours.length) return { code: "noport", ports: "", names: all };
  const held = [];
  for (const p of ours) {
    const was = p.connection;
    try {
      await p.open();
      if (p.connection !== "open") held.push(p.name);
    } catch (_) {
      held.push(p.name);
    }
    if (was === "closed" && p.connection !== "closed") { try { await p.close(); } catch (_) { /* closing is best effort */ } }
  }
  const uniq = [...new Set(held)];
  return { code: uniq.length ? "inuse" : "notfound", ports: uniq.join(", "), names: all };
}
