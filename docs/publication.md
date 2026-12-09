# Publication checklist (maintainer)

- [x] Private GitHub repository and RC50 source prepared.
- [x] Native RC50 package-test and basic cross-firmware compatibility on original flash revision recorded in [validation](release-validation.md).
- [ ] Confirm remaining rights review in [SOUND-PROVENANCE.md](../SOUND-PROVENANCE.md), including embedded material and inherited Git history. Do not publish private unit backups.
- [ ] Confirm sustained audio, storage and MIDI; recheck identity availability and ask Hub about extended identity interrupted-update recovery.
- [ ] Verify local package SHA-256 against the recorded RC50 hash; confirm source checkout and executable build script. Do not rename the candidate binary to a final release.
- [ ] Make repository public after review. Enable Settings → Pages → Deploy from a branch → main → /docs. Check the emulator and PDF before adding play/cheat URLs to fmhub.json.
- [ ] Create GitHub release v1.0.0-rc50 (prerelease) at the matching source commit, attaching tested .fwsc and manifest. If choosing a final v1.0.0 instead, change version, rebuild and retest that exact package first.
- [ ] Submit to https://thefirmwarehub.com/submit/ after rights and hardware review. Open confirmation email and insert the actual verify code in fmhub.json. Test direct web installation when available.

No automatic publishing or flashing is enabled.

Before changing visibility, review the historical Git objects as well as the current tree. Removing SDK binaries in a normal commit does not remove them from history. If rights remain uncertain, use a separately prepared clean-history public repository after maintainer approval. Replace docs/user-guide.pdf with the RC50 guide; no binary PDF upload was performed in this commit.
