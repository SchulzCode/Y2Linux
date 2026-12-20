# Joint issue review · 2026-12-20

Snapshot of open issues excluding PRs, 17 Linux and 40 Reborn. See the [live queue](https://github.com/issues?q=is%3Aissue%20is%3Aopen%20repo%3ASchulzCode%2FY2Linux%20repo%3ASchulzCode%2FY2Reborn) for changes. Proposed routing uses titles, labels and selected report details. Recheck comments and approvals before implementation. P0 calls for immediate triage, P1 affects reliability, P2 needs clarification or focused follow-up, P3 is a scope review. Priorities do not assert root cause or promise inclusion.

## C01 · First boot

| Evidence | Linux #187 | Reborn #307 |
|---|---|---|
| Updater CE | Linux Mint, Beta 9.3.69 | macOS, Beta 9.3.70 |
| Starting point | Stock 3.2.8 FM, no immediate stock reflash | Stock 3.2.8 and 3.2.0 attempts |
| Outcome | Failure screen with and without microSD | Stuck on first startup |
| Unknown | Last successful stage and rescue reason | Last successful stage and whether a timeout occurs |

[Early init](../initramfs/production/init) records stage and uptime in `/run/y2/boot-stages.jsonl` and logs stages to the kernel. This file is volatile. Use only available, sanitized evidence from a test device. A failed boot may leave no accessible file. The [UI map](https://github.com/SchulzCode/Y2Reborn/blob/main/crates/reborn-ui/src/boot.rs) collapses five stages into one message.

| Last stage | Next observation to separate |
|---|---|
| storage_discovery | Partition discovery, identity and missing devices |
| rescue_update | Pending update journal and next root lookup |
| storage_preflight | Read-only mounts, schema, contract and executable checks |
| fsck_start | Which of the two filesystems and which return code |
| fsck_complete | Writable mounts and progress to root_data_mounted |

Compare stage, reason and installation path. Link as duplicates only after matching failures. If evidence is unavailable record “unknown” and keep both open. Never ask a reporter to format their only copy to reproduce a fault.

## C02 and C03 · Separate controls

Linux #191 reports an accessible card on a computer after an update. Record card detection, mount result, USB ownership and library visibility in that order. Compare a known-good spare on the same build. Keep #174 as a separate check-failure report. For #117 compare transfer with sleep enabled and disabled using disposable files and verify hashes after safe reconnect.

## All reports

| Priority | Task | Investigation | Source | Report |
|---|---|---|---|---|
| P0 | C01 | Early boot | [Linux #187](https://github.com/SchulzCode/Y2Linux/issues/187) | Couldn't start at "Preparing storage" after first install (Updater CE, from stock 3.2.8) |
| P0 | C01 | Early boot | [Reborn #307](https://github.com/SchulzCode/Y2Reborn/issues/307) | Stuck on 'Preparing Storage' |
| P0 | C02 | Removable media | [Linux #191](https://github.com/SchulzCode/Y2Linux/issues/191) | After updating to version Beta 9.3.70, the SD card fails to mount |
| P1 | C03 | Storage diagnosis / USB | [Linux #174](https://github.com/SchulzCode/Y2Linux/issues/174) | Y2 Storage Check Failed |
| P1 | C03 | Storage diagnosis / USB | [Linux #117](https://github.com/SchulzCode/Y2Linux/issues/117) | Sleeping mid-USB file transfer breaks connection |
| P1 | C04 | Media reader | [Linux #145](https://github.com/SchulzCode/Y2Linux/issues/145) | Video and audio Desync |
| P1 | C04 | Media reader | [Linux #137](https://github.com/SchulzCode/Y2Linux/issues/137) | HLS Radio Fail to Play |
| P1 | C04 | Media reader | [Reborn #275](https://github.com/SchulzCode/Y2Reborn/issues/275) | Fix M4B chapter discovery when FFmpeg returns no chapters or cannot open the file |
| P1 | C04 | Media reader | [Reborn #276](https://github.com/SchulzCode/Y2Reborn/issues/276) | Retry audiobook chapter reads after transient failures instead of caching an empty result |
| P1 | C04 | Media reader | [Reborn #277](https://github.com/SchulzCode/Y2Reborn/issues/277) | Log when Y2Reborn's cumulative local media read budget blocks opening a file |
| P1 | C05 | Power | [Reborn #183](https://github.com/SchulzCode/Y2Reborn/issues/183) | Battery drains super quickly |
| P1 | E01 | Book list latency | [Linux #192](https://github.com/SchulzCode/Y2Linux/issues/192) | Severe scrolling lag in Audiobook chapter list with 1,000+ individual files |
| P2 | C06 | Navigation and labels | [Linux #193](https://github.com/SchulzCode/Y2Linux/issues/193) | After adding a song to queue the list jumps back up to queue |
| P2 | C06 | Navigation and labels | [Reborn #293](https://github.com/SchulzCode/Y2Reborn/issues/293) | Hebrew titles show as � and would read backwards: Hebrew fallback font and right-to-left order |
| P2 | C06 | Navigation and labels | [Reborn #300](https://github.com/SchulzCode/Y2Reborn/issues/300) | Split ";" in Album Artist when Artists List is set to Album Artist |
| P2 | C06 | Navigation and labels | [Reborn #125](https://github.com/SchulzCode/Y2Reborn/issues/125) | Audiobook Long Titles |
| P2 | D03 | Platform boundaries | [Linux #183](https://github.com/SchulzCode/Y2Linux/issues/183) | How should a foreground ARM app handle display, wheel input and suspend? |
| P2 | D03 | Platform boundaries | [Reborn #260](https://github.com/SchulzCode/Y2Reborn/issues/260) | Remove Hardware dependent code from Y2Reborn |
| P2 | A03 | Support and diagnostics | [Reborn #305](https://github.com/SchulzCode/Y2Reborn/issues/305) | Videos directory improvement question |
| P2 | A03 | Support and diagnostics | [Reborn #304](https://github.com/SchulzCode/Y2Reborn/issues/304) | Show which files could not be read after a library scan |
| P3 | G01 | Skin and presentation | [Linux #186](https://github.com/SchulzCode/Y2Linux/issues/186) | Skins animation 2 |
| P3 | G01 | Skin and presentation | [Linux #190](https://github.com/SchulzCode/Y2Linux/issues/190) | Audiobooks in folder change image with each book |
| P3 | G01 | Skin and presentation | [Reborn #309](https://github.com/SchulzCode/Y2Reborn/issues/309) | Feature Request: Body Text has an option to scroll vertically |
| P3 | G01 | Skin and presentation | [Reborn #303](https://github.com/SchulzCode/Y2Reborn/issues/303) | Feature request: Optional battery percentage display |
| P3 | G01 | Skin and presentation | [Reborn #264](https://github.com/SchulzCode/Y2Reborn/issues/264) | Enhancement: smooth edges on Cover Flow's tilted covers (4x MSAA) |
| P3 | G01 | Skin and presentation | [Reborn #249](https://github.com/SchulzCode/Y2Reborn/issues/249) | Sharper text: put stems and tops of the home menu and list fonts on whole pixels |
| P3 | G01 | Skin and presentation | [Reborn #173](https://github.com/SchulzCode/Y2Reborn/issues/173) | Please add new Skins i made |
| P3 | G01 | Skin and presentation | [Reborn #165](https://github.com/SchulzCode/Y2Reborn/issues/165) | Feature Request: Scrolling Ticker Tape Motion For Text Overflow |
| P3 | G01 | Skin and presentation | [Reborn #152](https://github.com/SchulzCode/Y2Reborn/issues/152) | Feature Request - Peak meter functionality in Now Playing Screen |
| P3 | G01 | Hardware or system scope | [Linux #189](https://github.com/SchulzCode/Y2Linux/issues/189) | A supported way to start a different front end in place of Reborn, kept across updates |
| P3 | G01 | Hardware or system scope | [Linux #172](https://github.com/SchulzCode/Y2Linux/issues/172) | Findings from the stock firmware: Y2 hardware Y2Linux doesn't use yet |
| P3 | G01 | Hardware or system scope | [Reborn #306](https://github.com/SchulzCode/Y2Reborn/issues/306) | Integration of USB-C Bluetooth Dongle like BTD 700 |
| P3 | G01 | Hardware or system scope | [Reborn #287](https://github.com/SchulzCode/Y2Reborn/issues/287) | FM radio: station names, radio text, mono, wide band and station logos |
| P3 | G01 | Hardware or system scope | [Reborn #281](https://github.com/SchulzCode/Y2Reborn/issues/281) | Feature request/question: changing boot logo/animation |
| P3 | G01 | Wheel, controls and audio | [Linux #185](https://github.com/SchulzCode/Y2Linux/issues/185) | Quick menu, audio output |
| P3 | G01 | Wheel, controls and audio | [Reborn #302](https://github.com/SchulzCode/Y2Reborn/issues/302) | Proposal: the list starts moving sooner when you turn the wheel |
| P3 | G01 | Wheel, controls and audio | [Reborn #301](https://github.com/SchulzCode/Y2Reborn/issues/301) | Proposal: smoother scrolling: a wheel step jumps 80% of the way on its first frame |
| P3 | G01 | Wheel, controls and audio | [Reborn #308](https://github.com/SchulzCode/Y2Reborn/issues/308) | Add a shipped EQ profile for the KZ ZS10 Pro 2 |
| P3 | G01 | Wheel, controls and audio | [Reborn #259](https://github.com/SchulzCode/Y2Reborn/issues/259) | Add Replaygain support with ability to select track gain if shuffling |
| P3 | G01 | Wheel, controls and audio | [Reborn #252](https://github.com/SchulzCode/Y2Reborn/issues/252) | Feature Request: Add option to turn Play/Shuffle All From Lists |
| P3 | G01 | Wheel, controls and audio | [Reborn #251](https://github.com/SchulzCode/Y2Reborn/issues/251) | Feature Request: Add ‘Pause / Play Selected’ to Button Actions List |
| P3 | G01 | Wheel, controls and audio | [Reborn #233](https://github.com/SchulzCode/Y2Reborn/issues/233) | Ability to Change Volume Step Amount |
| P3 | G01 | Wheel, controls and audio | [Reborn #187](https://github.com/SchulzCode/Y2Reborn/issues/187) | Sleep timer that starts by itself whenever playback starts (like Rockbox "Sleep timer on startup") |
| P3 | G01 | Library and discovery | [Linux #154](https://github.com/SchulzCode/Y2Linux/issues/154) | Artist Dropdown Menu |
| P3 | G01 | Library and discovery | [Linux #86](https://github.com/SchulzCode/Y2Linux/issues/86) | Allow "Artist" and "Album Artist" to coexist under the Music section |
| P3 | G01 | Library and discovery | [Reborn #298](https://github.com/SchulzCode/Y2Reborn/issues/298) | On-device file deletion |
| P3 | G01 | Library and discovery | [Reborn #296](https://github.com/SchulzCode/Y2Reborn/issues/296) | Feature Request: Separate Audiobooks and Podcasts directories from Music |
| P3 | G01 | Library and discovery | [Reborn #285](https://github.com/SchulzCode/Y2Reborn/issues/285) | Different sorting options for genres, artists, and playlists |
| P3 | G01 | Library and discovery | [Reborn #255](https://github.com/SchulzCode/Y2Reborn/issues/255) | Album Year + Month/Day |
| P3 | G01 | Library and discovery | [Reborn #229](https://github.com/SchulzCode/Y2Reborn/issues/229) | Offline Smart Mixes & Library Suggestions (On Repeat, Forgotten Gems, Decade/Genre Mixes) |
| P3 | G01 | Library and discovery | [Reborn #136](https://github.com/SchulzCode/Y2Reborn/issues/136) | Feature Request; Add ability to read and play .CUE playlist files that are associated with conjoined Albums. |
| P3 | G01 | Online integrations | [Reborn #227](https://github.com/SchulzCode/Y2Reborn/issues/227) | Get music from a network share |
| P3 | G01 | Online integrations | [Reborn #211](https://github.com/SchulzCode/Y2Reborn/issues/211) | Feature Request: Add ListenBrainz Support |
| P3 | G01 | Online integrations | [Reborn #190](https://github.com/SchulzCode/Y2Reborn/issues/190) | Plex and Jellyfin media server support (music streaming, optional video) |
| P3 | G01 | Online integrations | [Reborn #19](https://github.com/SchulzCode/Y2Reborn/issues/19) | podcasts: a proposal for RSS podcasts with a keyless directory |
| Info | — | Posting guidance | [Linux #111](https://github.com/SchulzCode/Y2Linux/issues/111) | Read first: search before you post, and ideas that won't be built |
| Info | — | Posting guidance | [Reborn #118](https://github.com/SchulzCode/Y2Reborn/issues/118) | Read first: search before you post, and ideas that won't be built |

Refresh by comparing both repositories with `is:issue is:open` against this dated table. Preserve original IDs and distinguish equal numbers across repositories. Record subsequent decisions on the original thread.
