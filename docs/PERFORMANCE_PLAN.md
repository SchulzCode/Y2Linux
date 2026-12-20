# E01 · Long audiobook lists

[Linux #192](https://github.com/SchulzCode/Y2Linux/issues/192) reports smooth scrolling near 600 files and stalls at 1,040 and 1,600. These are observations from one report. No benchmark has run yet.

1. Generate synthetic books with 100, 500, 600, 1,000, 1,040, 1,600, 2,000 and 5,000 equal-length parts. Keep cover, title length, format and storage constant. Save a manifest with hashes.
2. Compare the same book while stopped and playing. Repeat with chapter marks already loaded. [views_books.rs](https://github.com/SchulzCode/Y2Reborn/blob/main/crates/reborn-ui/src/views_books.rs) borrows a playing book but can build another listening state. Count calls to listening, page_rows and chapter_row before choosing an optimization.
3. Use a release build, default skin and identical device settings. Separate first open from warm scrolling. Replay 100 steps down then up within bounds, with fixed spacing. Keep one warm-up and five measured runs per cell. Record selection ID after every step.
4. Time dispatch, state change and presentation with a monotonic clock. For each run report p50, p95 and worst frame and input latency, missed frames, CPU, peak RSS and allocations. Keep the range across runs. Compare identical traces on baseline and candidate in alternating order.
5. The proposed 60 Hz target is p95 frame time at most 16.67 ms. Report actual display cadence and input latency separately. Reject skipped selections, stale chapter names, wrong resume positions or memory that grows across repeated closes. Measure on a Y2 before calling a result device-ready.

If row generation dominates, trial visible rows first. If rebuilding spans dominates, compare reuse keyed by book, library revision and chapter updates. Test scan completion, switching books, newly arrived marks and resume after restart. If neither dominates, retain the baseline and investigate I/O or presentation.
