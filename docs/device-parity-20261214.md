# Hardware parity and targeted release checks

The user explicitly excluded an end-to-end campaign playthrough from the
release test scope. These are targeted checks, not a completion certificate.
The tested ordinary eboot SHA-256 is
`9e68a0bbf504ffd0bc860bf96a6ccb8dfe896b3397a78f781f265e89b224715b`.

## Completed A/B coverage

- The reference and rebuilt ordinary eboots loaded the eleven story entry
  points using the original startlevel marker. These checks cover area
  loading and map access, not all mission progression.
- Controller oracle: 146/146 scenario traces, 4,096 analog comparisons,
  265 parser events, and the previous keypad/script fixtures matched.
  The ordinary rebuilt keypad emitted all five keys (204–208) and their
  releases; the reference keypad run coredumped.
- Regular combat and shake QTE recovered on both builds
  (`191421-original-qte-controlled`, `191912-ours-qte-controlled`).
- Autosave round trip **passed**. A diagnostic-only mission 2/Start fixture
  allowed the original game script in PlaneEntrance to write a real
  20,000-byte save, SHA-256
  `abb39c179984f9d0ceb5c4a164ab359f669ca7c4ea911e75ecf11132f40899a7`.
  Both ordinary eboots, in separate fresh processes with no story override,
  opened Load Game / Select Autosave, selected the checkpoint, entered the
  room and opened the map. The two maps differed in only two of 494,190
  non-overlay pixels (99.9996% exact). Both rewrote the same save:
  `d5b79ccd6d95623cfe252b68295a9cb23238754c6554998eef1604634f1e599f`.
  Evidence: `195548-ours-mission2-real-checkpoint`,
  `200016-original-mission2-autosave-confirmed`,
  `200123-ours-mission2-autosave-confirmed`.

## Boss-specific coverage

| Encounter | Evidence | Scope |
|---|---|---|
| Infirmary, mission 4 | `201027-ours-boss4-infirmary`, `201356-ours-boss4-qte` | Initial mission fixture 4/2; real medical-supplies pickup triggers the native boss cutscene; QTE prompt and subsequent door transition observed with controller input. Diagnostic build, not a full A/B kill test. |
| Plane Cargo, mission 8 | `200818-ours-boss8-cargo` | Initial mission fixture 8/5; native script advanced to 8/6, Tyrant rendered, countdown, combat input and map observed. Diagnostic build; no verified kill or escape completion. |
| Warehouse, mission 11 | `200242-ours-boss11-fixture`, `200457-ours-boss11-retail`, `200653-original-boss11-retail` | Game-generated chapter 11 save loaded through Select Chapter on both ordinary eboots. Boss intro, live boss, repeated aim/fire input and map confirmed without coredump. Initial map 99.915% exact outside the overlay. Later captures diverged in live animation/input state; the replay is not frame-locked. No verified victory, final switch or ending. |

The final boss save remained identical on both builds. A matched save is
not proof that the boss was defeated. The generator-tunnels chase was not
replayed through its entire mission sequence. Do not claim that every boss
victory or the game's ending has been verified.

## Test isolation

`tests/story_fixture.c` is linked only when both `RDG_BUILD_STAGE=story_stage`
and `RDG_STORY_TEST=1` are set. It uses the pinned game's original start
path and guarded story getters to set a mission/submission once, before
the first relevant room script query. It does not write a save, modify
enemy HP, skip a QTE, force a victory or replace story scripts. The original
game creates its own saves. Ordinary release binaries do not include it.
Exploratory live-VM/console load calls coredumped during fixture development;
those experimental calls were removed rather than promoted into production.
The original raw binary and local extracted game assets stay under ignored
local directories.

All sessions used the shared devkit only when idle, closed their own app,
removed their marker files and restored the pre-test save set with
byte-for-byte SHA-256 verification. Run paths above are under
`build/parity-device/20261214-*`. Raw screenshots and proprietary fixture
saves remain local.

The tested ordinary build is a release candidate under the targeted smoke
scope. Full boss victory coverage and packaging/licensing compliance are
separate gates. No VPK or source publication was performed.
