# RC50 publication gate / RC49 historical validation

User-reported native audit: PASS, MMIO PASS, no errors. Image 267016/581564 bytes; RAM 82828/98304 bytes; pool 302776/344064 bytes; wrapped loader 6975 bytes. Package-test: PASS, product FM-1_950, 610131 bytes, SHA-256 `2ca60c97c30f93e7a546594acd3e4f39b54087d75465a2d635fc8d0700c5d778`. The actual package is on the maintainer’s Mac, not in this archive.

User-confirmed physical testing: RC41 scale/root changes and apparent clean audio; RC49 Probability control works. Do not interpret this as complete hardware validation.

- [x] Check existing FM-1_950 identity: already shared by CS-1, OPN-1 and S1Vave (Hub catalogue, 2026-12-08).
- [x] Maintainer checked FM-1_9222: free on the Hub (2026-12-08). Recheck before submission; extended-identity interrupted-update support still requires confirmation.
- [x] RC50 native package-test PASS (maintainer log, 2026-12-08): product FM-1_9222, 610131 bytes, SHA-256 `ac8e102b21ab66487863230f54a09acf81b9c4315c7d3de487d0078816e2e984`. MMIO PASS; reported image 267016/581564, RAM 82828/98304, pool 302776/344064, loader 6975 bytes: identical resource usage to RC49.
- [x] RC50 identity verified on physical FM-1 via `./fm1 identify` (maintainer log, 2026-12-08): `FM-1_9222 (on CoralFlower FM-1)`.
- [x] Demonstrate stock recovery, installation from stock and another custom firmware, and normal web exit to another firmware (see records below).
- [x] Original unit-specific V15 backup successfully restored and booted; M-Flasher automatic backups recorded.
- [x] Install RC50 from stock V15 via M-Flasher with stock bootloader retained; write verification and normal operation confirmed on 2026-12-08.
- [ ] Verify device identity and storage after this installation.
- [x] Leave RC50 for FMINI 1 through The Firmware Hub web installer; normal operation confirmed (exact FMINI 1 version not recorded).
- [x] Reinstall RC50 from FMINI 1 using M-Flasher; successful installation reported by maintainer.
- [ ] Verify normal web installation of RC50 when its installer becomes available.
- [ ] Verify polyphony + reverb + sequencer + mutation, save/reboot, external MIDI.
- [ ] If available test both flash chip variants; otherwise disclose which was tested. Source accepts both IDs in app and loader, not a physical guarantee.
- [x] Record test dates, RC50 source commit `edf286ea97f9d28680d49008bed28b0473e9ab6f`, reported package hash and tested flash revision. Maintainer build log supplies hash; local working-tree cleanliness was not independently verified.

## RC50 initial physical smoke test — 2026-12-08

Maintainer reports successful installation from RC49 using M-Flasher and apparently working operation on the physical FM-1. This is a preliminary smoke test, not full physical validation. Device-reported identity, sustained audio, storage, MIDI and cross-firmware installation/recovery remain to be verified.

Device identity readback confirmed by maintainer: `FM-1_9222 (on CoralFlower FM-1)`.

## Stock V15 full-flash recovery — 2026-12-08

Maintainer restored the original unit-specific full-flash backup using M-Flasher 0.12.1. Flash chip 0x856014 (original revision), key 0x980F. M-Flasher reported FM-1 015 (stock), stock M-VAVE bootloader, firmware check OK, and successful write verification. Maintainer confirmed normal boot and functioning stock firmware. Full-flash recovery PASS on this unit. Later web exit to FMINI 1 is recorded below.

## RC50 installation from stock V15 — 2026-12-08

M-Flasher 0.12.1 reported successful verified firmware write from stock V15, with stock M-VAVE bootloader retained. Maintainer confirmed normal operation after reboot. Original flash revision 0x856014. This establishes installation via M-Flasher, not the normal web/OTA update route. Later cross-firmware and web exit tests are recorded below.

## Cross-firmware web update — 2026-12-08

Maintainer reports successful transition from DRIFT STATE RC50 to FMINI 1 directly through The Firmware Hub website, followed by functioning FMINI 1 operation. Normal web exit from DRIFT STATE passed on the tested unit. Return installation is recorded below. Exact FMINI 1 version was not recorded.

## Return from FMINI 1 — 2026-12-08

Maintainer reports successful RC50 reinstallation from FMINI 1 using M-Flasher. Cross-firmware installation and exit demonstrated on original flash revision. RC50 web installation, extended-identity interrupted-update recovery, sustained audio, storage and MIDI checks remain separate validation items.

## Public preview readiness — 2026-12-09

Maintainer reports that RC50 performed well during personal use and promotional audio/video recording; no significant issues were reported in those sessions. This is not a formal sustained stress test. External MIDI and persistent storage verification remain outstanding. Maintainer confirms no personally imported presets, samples or waveforms; this does not independently establish rights to every inherited component. Clean-history public candidate rebuilt with native audit and package-test PASS, identical reported SHA-256 ac8e102b21ab66487863230f54a09acf81b9c4315c7d3de487d0078816e2e984. Distribute as a prerelease with limitations disclosed and invite bug reports.
