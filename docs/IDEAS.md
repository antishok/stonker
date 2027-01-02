# Feature ideas and replay findings

Use this page to decide what to try next and which experiments are worth repeating. [Automation](AUTOMATION.md) describes current behavior. [Recording](RECORDING.md) explains how to capture a session.

When suggesting a change, add or update its entry here. Include the question, status, evidence and next test. For simulations, include the date, version, sample, settings and comparison metric. Keep earlier conclusions visible when new evidence changes the decision.

## Open experiments · reviewed January 2, 2027

Read this list before the next replay or Shadow review. Keep an item here until a decision is recorded. Version 0.16.2 records seven parallel Shadow trials on fresh Warrior premarket sessions. See [Scanner comparisons](SCANNER.md#pullback-comparisons-in-0162). Compare each with the regular control, report unfinished trades separately and track results by morning. Production rules remain unchanged.

1. **Pullback buying volume.** Keep the existing entry as control. Count estimated buyer shares above the prevailing midpoint over the last second including the trigger, using quotes at most 2.5 seconds old. Test at least 10,000 shares with no pressure floor. Compare with 60% above-midpoint dollar volume over two seconds and with both 60% and 10,000 shares over two seconds. Keep the one-second 10k benchmark. Track 17.5k and 25k over two seconds with 60% pressure, with and without the original early exit. Retain the two-second 10k comparison for offline replay. Defer adaptive sizing.
2. **Failed breakouts.** Compare the two-second exit below with and without the 10,000-share filter. Keep the older 18–20 second exit separate. That one needs bid below entry, peak below +0.25R and either a 0.5% bid drop in one second or less than 35% buying on at least $5,000 over two seconds.
3. **Other comparisons.** Keep 10% vs 13% minimum run and the existing Squeeze vs Pullback comparison on the same fresh scanner activations. Check missed winners, later entries, overlapping losses and open positions. Keep depth research on hold pending incremental benefit over the same tape-only signal.
4. **Slower premarket setups.** Tested January 2. Keep five seconds. One-minute and five-minute entries failed the robustness check below.
5. **Systematic dataset expansion.** October through December tested January 2. Forward Warrior collection pending. Omit broker eligibility screens from strategy research until revisited. Collect consecutive premarket sessions with market-recorder using a fixed, documented screen. Include slow days, failures and no-trade windows. Rank only by data available at each observation. Preserve alert times and feed gaps, track ETF labels separately, deduplicate symbol-days and reserve later dates before tuning. Keep recap selections, custom scans and actual Warrior sessions separate.

### Independent Scanner switches · 0.17.1 · January 2, 2027

Trade evaluates Pullback separately so a simulated fill or cooldown cannot suppress an account signal. Shadow includes premarket Combined without saving a recording. Synthetic checks exercise a broker signal while simulated Pullback is holding, plus Trade alone. On the next recorded Paper session compare accepted signals, busy skips and fills against Shadow. Keep the version boundary in the forward results.

### Scanner orders alongside Shadow · 0.17.0 · January 2, 2027

Shipped **Trade** for the connected account. Compare each accepted Pullback signal with the account order, including unfilled orders, late fills, fees, rejected orders and busy skips. The broker and simulation share the Pullback signal stream, so a simulated position or cooldown can suppress later entries. One Automation controller serializes broker trades and keeps the account risk reservation. Combined and Squeeze remain simulations. Synthetic transport tests cover both account modes and disconnect handling. Next check a complete Paper session against scanner.tsv and actions.tsv. Keep broker outcomes separate from the three Shadow comparisons over the forward sample.

### Squeeze spread and strategy selection · 0.16.8 scanner preview · January 2, 2027

Shipped the one-cent signal cap for Squeeze alone and within Combined. Keep the 1% ceiling too. Pullback remains primary. Keep standalone Squeeze as a diagnostic, and Combined as a Shadow comparison. No changes to order limits, exits, price filters or turnover thresholds.

Across 584 non-ETF premarket windows on 64 dates, the cap improved Combined after fees in 12 of 12 paired timing and trade-size comparisons without extra entry gates. In the 100+ share replay at 300 ms plus one adverse cent a side, Combined moved from -177 to +615 USD. Removing the two exceptional squeezes reduced capped Combined to -1,170 versus -695 for Pullback. Excluding those spikes, Pullback beat capped Combined in 11 of 12 comparisons. The same mornings were reused. Simulated results alone do not establish live profitability.

**Decision for the next 20 Warrior mornings.** Freeze the settings and versions for the next 20 consecutive trading mornings from the first 0.16.8 run. Use Scanner Record + Shadow from 06:00 to 09:30 ET. Use the same subscriptions, manual skips and fees for both arms. Count quiet days and report gaps. Combine restarts by date and do not replace weak or missing dates. Include only premarket entries and follow each exit. Report any unresolved position separately.

Advance Combined to a supervised Paper evaluation only if all checks pass. Require complete matched observations on at least 18 mornings and at least ten dates with different fills. Require positive Combined net and a positive paired net difference versus Pullback both as recorded and under a replay with 300 ms delay and one adverse cent per side. In each run remove the date contributing the most to that difference and require both totals to remain positive. Require no larger peak-to-trough drawdown in cumulative end-of-day net than Pullback in either run, and no unresolved positions. A missing stress comparison fails the check.

At morning 20, keep Pullback primary and shelve this Combined version if any check fails, including insufficient activity. If both lose, neither advances. Passing qualifies for Paper evaluation only. No automatic live switch. These are project decision criteria chosen before the new sample. They offer no statistical guarantee.

### Manual scanner veto · shipped in 0.16.7

**Scanner → Top Gainers → Skip** excludes a symbol until unchecked or monitoring ends. Existing simulated exits remain active. Audit veto events on the next recorded session and distinguish discretionary skips from filter failures.

### Quote timing · January 1, 2027 · offline, 0.16.6 rules

MNDR on October 12. The 07:10:15.042 ET print triggered a $1.27 breakout with a $1.28 limit. The 180 ms delayed Shadow check still saw the $1.26 ask sampled at the second boundary and rejected it as below the trigger. The underlying SIP ask was already $1.27. The next 250 ms snapshot arrived too late for that check. Standalone broker submission has no corresponding delayed refusal. This is a simulation discrepancy. An actual execution is unknown.

Across 479 unique premarket symbol-days, replayed 20 ms dispatch with 100+ share trade prints and five 250 ms quote phases spaced 50 ms apart. Only the last valid update in a populated interval is delivered, including size. Use the first-fill Combined owner, 300s local-high proxy, $50 risk and fees. Replays assume continuous feeds, not historical Warrior membership. On 384 windows with a no-flag Paper lookup and excluding 11 identified ETFs, 123 symbol-days had a baseline-delay fill in at least one phase, 98 in all five. The January eligibility snapshot is a proxy. MNDR and CLWT were absent from that lookup. Treat unknown separately.

The original Shadow model sees the same sampled book for signals and simulated executions. Over the 384 windows its normal closed net ranged from -$388 to +$658 (median +$36). With 300 ms and one adverse cent it lost at all five phases, from -$1,365 to -$488 (median -$825). Full-resolution quote reference -$211 / -$1,327. Up to two unfinished trades excluded per run. The unfiltered 479-window reference was +$5,388 / +$3,533. Differences across symbol sets are not a causal estimate of restriction costs.

For an independent fill check, leave the strategy on the sampled book and match submitted limits against the latest valid underlying SIP quote at the end of the 20 ms arrival bucket. Use displayed size, limit checks, sale retries and the same fees. Remove delayed strategy rechecks for buys in this offline comparison. It models neither queue position nor broker routing. MNDR's first trade filled in all five normal phases at $1.27, net +$482 to +$489. The simulation cannot establish whether a real order filled.

In this second model, the six October windows returned +$432 to +$508 across the normal phases compared with +$11 to +$582 in Shadow. Across the 384 screened windows, Combined lost at every phase, normal -$707 to -$309 (median -$477), stressed -$1,764 to -$1,288 (median -$1,572). Including eight more with unknown or missing checks put normal median at +$325 and stressed median at -$788. Exclude unfinished positions (one or two per phase). Preserve both models as separate comparisons and leave execution unchanged. Use the known subset and show unknowns separately. A missing check does not establish ineligibility.

### Light watch · January 1, 2027 · 0.16.6

Use four full feeds by default to leave room for standalone Automation on an account with five tick streams. Use the existing dashboard for watchlist prices and cumulative volume. Keep fresh HOD priority, then use $500k and $100k estimated turnover bands over 30 seconds before rank. Moving on every short price burst caused more rotations without increasing Warrior coverage.

Eight Warrior premarket captures, December 29–31. Use the recorded filter passes, ranks up to seven and 300s HOD window. Count ticker-days with at least 12 seconds of continuous selection before a displayed 5% or 10% rise within five minutes. See the scanner opportunity review below for the price screen. No simulated execution is implied.

Replaying recorded candidate frames with the 0.16.6 selector, four by rank covered 10 of 12 qualifying 5% moves, four with turnover covered 11, and five by rank covered 12. All covered the three 10% moves. Selection starts were 87, 93 and 111 respectively. With a 32-second lead the 5% counts fell to 8, 9 and 11. Only three mornings and some earlier frames lack volume.

Separate stress check using 426 custom Alpaca SIP recordings over 33 dates in November and December 2026. Reconstruct a limited ranking from recorded stocks after their own alerts, approximate prior close and local highs. Sample last and cumulative volume at 250 ms, reassess every second and allow 16 seconds between subscription starts on a symbol. Compare coverage of existing continuous-feed replay entries with prints below 100 shares excluded, 10% Pullback run, $50 risk, 180 ms delay. Require three seconds of selection for Pullback or twelve for Squeeze. Four by rank, five by rank and four with turnover respectively covered 68/69/70 of 76 Pullback entries and 67/67/68 of 87 Squeeze entries. At 300 ms plus one adverse cent the corresponding closed Squeeze counts were 60/60/61 of 79, excluding one unfinished. Four with turnover increased modeled subscriptions about 23% versus five by rank. One extra Squeeze accounts for the normal coverage gain.

These are readiness estimates. Rankings outside the sample, actual Warrior alerts, activation latency, open trade pinning, changed entry paths and fills are not reconstructed in the Alpaca comparison. The small differences do not establish a P&L advantage. Check actual subscription changes, time from promotion to first usable prints, interrupted positions and missed breakouts in fresh captures. Keep the 10k buyer-volume and failed-breakout studies separate.

### Combining Pullback and Squeeze · January 1, 2027 · 0.16.3 offline

**Shipped for comparison in 0.16.4.** As of 0.16.5, Trade history identifies the owner and shows Combined closed net and unfinished counts separately. [Combined](SCANNER.md#combined-comparison-in-0164) uses first-fill ownership in Scanner Record + Shadow. Review paired closed net by date, interrupted positions and blocked winners alongside both standalone strategies. Leave handoffs in offline replay.

Keep Pullback primary. If trialling one combined policy in Shadow, start with the first strategy to fill keeping that ticker for the window. Keep the independent controls. On Ross windows alone allowing handoffs led in all eight feed and timing scenarios, so preserve it as a replay comparison.

Correction during 0.16.4 verification. Excluded a window starting at 09:32 ET and clipped another at 09:30. Earlier historical comparisons using the original 46 or 54 Ross windows can include regular hours. Tested 53 Ross and 426 custom premarket windows. Prefer the Ross window on six overlapping ticker-days for 473 distinct symbol-days on 45 dates. Historical Alpaca SIP, 20 ms dispatch, 300s local high proxy for Pullback, existing Squeeze signal and one filled Squeeze per window. A pending order reserves the symbol, simultaneous signals favor Pullback, missed orders release it. Shared $50 risk budget per trade, $500 cumulative loss cap per symbol window, 120s cooldown after losses, no same-candle re-entry. The comparison does not model portfolio constraints, feed rotation or actual Warrior membership.

Closed net USD excluding prints below 100 shares, normal 180 ms / stressed 300 ms plus one adverse cent. Ross and custom columns overlap. Do not add them.

| Policy | Ross | Custom | Deduplicated | Unfinished in pooled set |
|---|---:|---:|---:|---:|
| Pullback | 585 / 344 | 1,074 / 138 | 1,728 / 545 | 1 / 1 |
| Squeeze | 763 / 719 | 3,287 / 1,692 | 3,868 / 2,346 | 0 / 2 |
| First filled trade only | 1,090 / 946 | 3,327 / 1,592 | 4,260 / 2,499 | 0 / 1 |
| First strategy keeps ticker | 1,113 / 902 | 3,905 / 2,129 | 4,894 / 3,015 | 0 / 2 |
| Either may re-enter | 1,313 / 1,156 | 3,786 / 1,578 | 4,987 / 2,732 | 1 / 3 |

Current tape and plan code replace the older historical Squeeze approximation here. Marking open trades at final bid less estimated fees leaves the 180/300 ms ranking unchanged. First-strategy retention led five of eight pooled comparisons across both feeds and 180/240/300/400 ms, handoffs led three. On the newest eight Ross windows handoffs earned +228 / +89 with no conflicts. Elsewhere a Squeeze loss blocked a +148 Pullback nine seconds later, while another ticker's open Pullback avoided a losing Squeeze and allowed a later profitable one.

The three biggest dates (Oct 7, Nov 23, Nov 27) dominate. Without them, pooled normal / stressed net was +1,100 / −72 Pullback, +486 / −1,035 first-strategy retention and +605 / −1,318 handoffs. Both combinations were negative without those dates on both feeds at each adverse fill delay. Under 300 ms fills first-strategy retention had 14 green and 31 red dates. Reassess on independent Warrior mornings, tracking missed winners and interruption of comparison positions separately. The Combined controller matched first-fill ownership, entry times and prices, close times and net results in 212 paired replays across the 53 premarket windows, two print filters and both baseline delays. No change to primary trading.

### Earlier Squeeze signals and spread checks · January 1, 2027 · 0.16.3 offline

Keep the control. Replayed 46 Ross-selected windows on 22 dates, 426 custom scanner windows, and seven Warrior sessions with feeds on three mornings. Historical tests used Alpaca prints with and without sub-100 trades. The existing historical control matched on all 472 windows for both feeds and both execution assumptions. Warrior timing and eligibility were reconstructed on fixed subscriptions. All numbers below are simulated closed net dollars, normal / stressed (180 ms / 300 ms plus one cent adverse slippage). Unfinished positions excluded.

Tested five-second percentage rise and two-second dollar turnover pairs (2/100k, 1/100k, 2/50k, 1/50k, 1/25k, 1.5/75k). Signal / fill spread limits in percent were 1/1, 1/1.5, 1/2, 1.5/1.5 and 2/2. Kept the chase limit fixed. Also checked 60 seconds instead of 30 for no progress. Selected results with 1% spread and the historical 100-share feed proxy follow.

| Rise / turnover / timeout | Ross | Custom scanner | Warrior |
|---|---:|---:|---:|
| 2% / $100k / 30s | +610 / +688 | +3,307 / +1,714 | −99 / −110 |
| 2% / $50k / 30s | +633 / +1,038 | +1,778 / +742 | −100 / −214 |
| 2% / $50k / 60s | +643 / +988 | +1,630 / +835 | −103 / −125 |
| 1% / $25k / 30s | +1,924 / +1,346 | +958 / +243 | −124 / −71 |
| 1.5% / $75k / 30s | +1,269 / +997 | +2,006 / +1,363 | −121 / −150 |

Control unfinished counts were 0/1 Ross, 0/1 custom and 1/1 Warrior. The 1% / $25k variant had 0/0, 2/2 and 3/3 respectively. Its Ross normal wins rose from 6/34 to 16/40, but stressed net excluding October 7 was −295. The Ross improvement also appeared on unfiltered prints. Relaxing only fill spread to 2% gave Ross +896 / +954 versus +750 / +515 on unfiltered prints. Two Warrior spread rejections avoided losses when admitted separately at 2.5% and 1.5%. A 60-second timeout saved one stressed early entry but weakened the control across both historical cohorts.

#### November Ross follow-up · January 1, 2027 · 0.16.3 offline

Decision: retain the 2% five-second rise and $100k two-second turnover. Stop pursuing either blanket reduction for now. Eight additional Ross selections over three premarket dates, clipped at 09:30 ET. Six overlap earlier custom scanner ticker-days, so the new batch is only partially independent. Preserve the original 472 and use one window per ticker-day when pooling. Historical windows begin at the selected recording time without Warrior selection history.

Closed simulated net dollars, $50 risk, 1% spread, 30s no progress. Normal / stressed means 180 ms / 300 ms with one adverse cent in stress. First three dates and total exclude prints smaller than 100 shares. No unfinished positions in these windows.

| Rise / turnover | Nov 4 | Nov 9 | Nov 13 | Eight total | All print sizes |
|---|---:|---:|---:|---:|---:|
| 2% / $100k | +84 / −28 | −16 / −25 | +107 / +105 | +175 / +52 | −1 / −28 |
| 1% / $25k | −128 / −109 | +76 / +64 | −44 / −36 | −95 / −80 | −139 / −183 |
| 1.5% / $75k | −94 / −108 | +43 / +57 | −25 / −3 | −76 / −54 | −51 / −61 |

The control led all 14 paired comparisons across both feeds and seven fill assumptions, including 100, 180, 240, 400 and 500 ms with one adverse cent. These are repeated simulations on three dates. Removing its largest winner reduced the filtered control to +68 / −53. Both earlier variants caught one rapid winner but used their first fill on premature entries elsewhere. On the two entirely new ticker-days all three lost money in aggregate.

Across all 54 Ross windows the filtered 1% / $25k still leads at +1,829 / +1,266 versus control +785 / +740. Excluding October 7 leaves stressed −375 versus −609. One stressed control position unfinished in the older set. Keep the more permissive rule as a historical benchmark only. Reconsider if it improves on independent Warrior mornings without relying on a single date.

Pullback on the same eight windows using the 300s local high proxy was +53 / +37 with 10% minimum run and −31 / −39 with 13%. The one-second 10k buyer-share minimum skipped the main winner and returned −11 / −14. The two-second failed-breakout exit alone gave +69 / +51. Keep current controls and continue tracking the exit trial on fresh scanner sessions.

### Scanner opportunity review · January 1, 2027 · 0.16.3 offline

Keep the current HOD window. Eight Warrior premarket sessions across December 29–31, roughly 6h38, seven with activations. Count each ticker once per day per screen. Measure the largest rise from a displayed top-seven price to a later displayed price within five minutes, breaking at gaps over five seconds. Displayed prices can lag and extrema are hindsight, not executable returns. Keep the filters in force at the start of each window.

- 11 ticker-days reached 10%. Three had a qualifying start with that much upside remaining, all three already activated with history ready. At 5% the counts were 25, 12 and 10 respectively. Five ticker-days had a 5% rise from a waitlisted snapshot, overlapping the ready group. Coverage can lapse mid-move. Four slots in seven sessions, five in one. All 111 activations reached history ready, median 1.12s, maximum 3.07s from activation. Excludes subscription setup.
- Replay on fixed recorded feeds with reconstructed gates and worker timing. Pullback at 10% run, 2% maximum below high, 100-share confirmation, 3R first target, 25% trim, $50 risk. HOD ages of 60, 300 and 600 seconds produced no fills. At 900 seconds or unrestricted the same extra setup lost $40.81 net at 180ms, lost $27.22 at 300ms plus one cent, and sometimes missed with different event batching. Removing the gate and allowing 10% below high lost $81.02 across two baseline fills. No profitable additional fills in four timing scenarios. This cannot simulate unrecorded quotes or changes in feed allocation.
- Squeeze had three closed losses totaling $98.70 net and one unfinished partial fill in baseline. Feed rotation interrupted the same comparison position in all four variants. Primary positions retain priority. Track interrupted comparisons separately and test continuity using independent matching quotes when available. Next compare first actionable quotes after waitlist promotion with uninterrupted feeds and review spread rejections during fast moves. Preserve selection and trading rules.

### Scanner timing and shared inputs · shipped in 0.16.3

The scanner now records market input clocks and Shadow decision boundaries, including empty timer passes and per-symbol eligibility masks. Shared Last decoding, quote updates and rolling buying windows reduce duplicated work. [Recording format](RECORDING.md#scanner-replay-timing-since-0163). Compare the first new sessions using the captured schedule against logged entries, fills, stops and net results. The older sessions below still require timing assumptions. Performance telemetry remains out of scope.

### Scanner timing and load audit · January 1, 2027 · 0.16.2

Replayed 12 older Warrior sessions with recorded settings, market events and reconstructed HOD eligibility. All ten logged Pullback entries were after 09:30 ET. Grouping consecutive messages at gaps up to 30 microseconds and shifting the projected broker clock by +20 or +50 ms reproduced 10 buys, 13 sales, two missed buys, 16 stop updates and net −$122.40. The largest fill timestamp difference was about 49 ms. Only two of 16 timing scenarios matched all of those results. Other plausible schedules ranged from −$165.08 to +$90.97. These parameters were selected retrospectively. Capture actual dispatch boundaries, monotonic timestamps, broker seconds and eligibility in future recordings to support exact replay. Avoid treating inferred dispatch groups as ground truth.

Five-feed Linux simulation with the recording writer enabled, processing quotes and trades through the engine and scanner in accelerated 20 ms batches. With all nine strategies, 15 messages per batch took median 0.10 ms and p99 1.71 ms. At 300 messages median was 1.45 ms and p99 5.72 ms, with three out of 1,000 batches over 20 ms. A concentrated burst of 494 trades on one feed plus four other feeds took median 4.62 ms and p99 20.51 ms over 400 iterations. At 494 trades on every feed per batch, median rose to 23.05 ms and 104 of 150 batches exceeded 20 ms. No recorder overflow or broker orders in these synthetic tests. Excludes network, Windows UI and broker latency. Measure dispatch time and recording backlog on the actual Windows worker. If needed, decode and aggregate accepted prints once per symbol while preserving independent positions, decisions and cooldowns.

Compared the 0.16.2 Pullback controller and all seven trial variants with the original research engine on ten selected historical recordings and four fill assumptions per variant. Initially 72 of 320 runs differed, including missed-order counts. The isolated controller lacked scanner gates. Reapplying the historical harness’s $0.90 minimum (WIMI), 300-second high-age proxy (ICCM) and premarket cutoff (PMAX) on the three affected recordings reproduced all 320 runs, including 915 fill events and 324 closes across repeated scenarios. The high-age proxy cannot reconstruct Warrior alerts. This checks implementation consistency, not independent performance or live Squeeze accuracy.

### Adaptive buying volume and recovery checks · January 1, 2027 · 0.16.1 offline

Same 472 premarket windows and 380-window primary subset as below. Reproduced the earlier controls. Compared fixed shares, dollars, planned order multiples, price scaling and recent buying activity across four fill models. Checked 100–600 ms of sustained weakness, later checks, deeper losses, tighter pressure and extra turnover before exiting. Use closed net after fees. December and the other months have informed prior experiments.

- One-second 10k with the original two-second exit remains the benchmark with more observations. It tied for the highest September–November score among rules with at least 12 normal and 12 stressed closes in that period, using the worst of four models after dropping each model’s best day. No adaptive one-second variant with the same exit improved all four.
- STAK still exited early at 600 ms. Requiring a 0.5R loss instead of 0.25R saved $128 on STAK under stress but cost $151 across seven other recordings. Keep the original exit for comparison.
- With 60% pressure over two seconds and the original early exit, 15k shares improved all four models over 10k by $48–49 across four recordings. Price scaling with 12,000 × sqrt(3 / price), bounded to 5–20k shares, returned +956/+441. Requiring eight times the previous 30 seconds’ average estimated buyer shares per second, bounded to 5–20k shares in the two-second window, returned +835/+485 on 12 closes. The 10k, 15k and these two adaptive variants all depended on the same five positive stressed windows. Only six to nine stressed closes per rule before December. Treat these as related findings.
- Extending fixed thresholds through 50k gave 284 distinct configurations in total. Fixed 20k matched the recent-activity rule’s primary net totals across all four models. Fixed 17.5k returned +981/+451 (13 stressed closes) and 25k +865/+523 (11). Both had zero unfinished positions. The same five windows were positive under stress as at 10k. The tighter 25k rule missed $179 on ICCM under normal fills. Across all 472 stressed net was +570 at 17.5k and +507 at 25k vs +522 at 10k over two seconds. Prefer simple thresholds for fresh comparisons. These results cannot select an exact cutoff.

### Exit and volume evidence · 0.16.1 offline

472 historical premarket windows. Primary subset of 380 across 45 dates after excluding identified ETFs and applying the current Paper eligibility snapshot as a historical proxy. Report Ross and custom scanner results separately. Closed net dollars after fees at $50 risk, normal 180 ms / stressed 300 ms with one adverse cent per side. Reused data, no independent validation.

- Pullback control +704/−327. One-second 10k +717/+353, including +424 Ross and −71 custom under stress. Removing the two best days leaves +37 stressed. Across all 472 the stressed result fell from +521 to +446. Two-second pressure alone +687/+78. Two-second pressure plus 10k +810/+283 on only 17 closes per model.
- Tested 54 early exits and 26 tighter profit exits per strategy. Pullback +882/−118 if exiting from 2 to under 3 seconds after first fill when bid is at least 0.25R below average fill, peak bid stayed below +0.25R, and at most 35% of the last second's dollar volume traded above midpoint on at least $1,000 turnover. Improved 18 of 19 affected stressed windows, with one $128 setback. Also improved at 240 and 400 ms. No tighter profit exit improved all four models. One unfinished position excluded per primary model.
- Squeeze control −685/−1,501. An exit from 1 to under 2 seconds with ask below fill and peak below +0.25R yielded −396/−826. Across all 472 stressed net fell from +2,380 to +601. Two stressed positions unfinished in both. Keep unchanged.

- With the two-second exit, one-second 10k +749/+395 (seven stressed improvements, one setback on STAK), pressure alone +878/+247 (nine improvements), two-second pressure plus 10k +921/+386 (five improvements). Small samples. Keep separate controls and check whether early exits sacrifice recoveries.

## Shipped in 0.15.9

The optional profit floor protects part of a run before or after a target sale. Automation → Exit → Profit floor defaults to off. In the December 30, 2026 offline 0.15.8 comparison across 34 matched and 426 custom scanner premarket windows, 10% minimum run with a 2.5R target returned $1,468. Activating at 2.5R with a 1.5R gap and taking 25% at 3R returned $1,981 at 10% run and $1,879 at 13%. Net includes fees and final bid marks. With 300 ms latency and one cent adverse slippage per side the three results were $810, $1,211 and $1,505. Existing exits at 13% returned $1,539 under stress. A separate regular-hours replay showed early protection can cut a large winner short. Compare both thresholds with and without protection on unseen recap and Warrior premarket data before considering a default change.

## Shipped in 0.15.8

Scanner now shows one current state, the HOD countdown, session results and closed trades. Keep the actual age of initial HOD alerts so starting late can use the remaining window. Check a dashboard reload and a returning ticker against scanner.tsv.

On December 30, 2026, the 0.15.7 replay with a 100-share print, 2.5R target and 2% HOD distance used the latest recorded high as a proxy for Warrior timing. The 34 matched windows were unchanged from 60 through 600 seconds. Across 426 other scanner windows net was $1,078 at 60 seconds, $1,062 at 120, $1,143 at 300, $1,039 at 600 and $936 with no gate. Only one date improved at 300 versus 60. With 300 ms fills and one cent adverse per side, 300 seconds lost $18 relative to 60 seconds. Keep the default at 60. Compare 300 seconds using actual Warrior observations and log how often feed selection changes.

## Shipped in 0.15.7

Optional minimum individual breakout print in Automation → Entry. On December 30, 2026, 0.15.6 offline simulations at 2% below HOD and 25% trim compared 1R without a filter against 2.5R and 100 shares. Matched net rose from $219 to $325 across 34 windows including an open position marked at bid less fees. Other scanner net rose from $682 to $1,078 over 426 windows, falling to −$135 without the strongest date. Keep zero as the default and compare with fresh Warrior feeds. Verify two small prints do not add up, a later valid print can confirm, and small trades still trigger stops.

## Shipped in 0.14.19

Historical downloads show progress on the recorder taskbar button so the user can follow a long download while working elsewhere. Hiding the recorder transfers progress to the main window if visible. Check cancel, completion and an IB error on Windows. Settings → General now saves Skip size-only quotes for the next download. Check persistence and the exported ignore_size_only flag.

## Shipped in 0.14.18

On December 26, 2026, the 0.14.17 replay experiment covered 25 historical recordings from 14 dates with 42 paired timing schedules and an 8% minimum run. A 60-second wait after net losses increased summed mean closed net P&L from $1,011.68 to $1,080.87. Waiting after every exit cut it to $598.02 by missing a large continuation. Requiring a complete new 8% run after each exit also missed the continuation. The selected rule changed five recordings. Test on new dates with multiple trades and compare 30 and 60 seconds after losses against zero. Timing schedules share the same price paths.

## Shipped in 0.14.17

Historical download diagnostics distinguish IBKR no-data errors, empty replies and ticks beyond the requested window. Previously all three could leave zero saved ticks without an explanation in the log. Offline tests cover each case. Check the next incomplete download against its `session.txt` counts.

## Open ideas

| Idea | Status | Next test |
|---|---|---|
| Detect late entries into exhausted breakouts | Next experiment | Compare early and late pullbacks in the same run. On EZGO, entries near $2.75 and $3.89 repeatedly lost money. Check whether the rule also blocks early winners on other symbols. Use only information available before entry. |
| Explain position size in the Monitor | Proposed | Show the risk, share and value limits, the binding constraint, requested shares and actual fill. Compare with the existing audit fields `byRisk`, `byShares`, `byValue`, `limitedBy` and `chosen`. Test partial fills and a nearly exhausted daily budget. |
| Position scale in Automation → Risk | Deferred | Preview effective risk, share and value caps from a single multiplier. Keep the daily loss cap independent. Revisit if multiple caps regularly bind. |
| In-app replay and settings comparison | Historical CLI available, in-app replay proposed | Replay one complete automatic recording offline and match its decisions before comparing settings. Show missed fills and timing sensitivity. Validate displayed size against paper executions. |
| Red candles that make higher highs | Untested | Check whether a meaningful retracement should count as a pullback even when the candle makes a higher high. |
| Reversal volume and MACD | Untested together | Compare volume over equal elapsed intervals, then isolate the MACD filter. Include failed breakouts and longer consolidations. |

## December 2026 replay results

### Test conditions

The main comparison used stonker 0.14.16 logic in a separate offline harness. It covered DDC, EHGO, EZGO, GNLN, HIHO, NRSN, PMAX, SEAT, SVRE and TRUG. [Offline replay](../tools/replay/README.md) now reproduces the reference runs using the production controller. Market data and personal settings remain external.

The reference profile used five-second entry candles, a 5% minimum run over 60 seconds, 1% max chase, 1.5% max spread with a 1¢ exception, and **Chop filter → After a loss** at 30% over 12 changes. Fixed risk was $50 with 2,000-share and $3,000 caps. Shadow used displayed size, 180 ms delay and 0.5045¢ per share per side. The first sale took 50% at 1R, where R is the initial risk per share including estimated fees. The remainder used breakeven protection and a one-minute trail.

IBKR historical timestamps resolve to seconds. The main comparison paired 21 variations from each of two timing models per recording, preserving order within each stream. The models varied the distribution of events inside each second. **42 timings still represent one price path per ticker.** Results below are simulated net USD after estimated fees. Combined results sum the ten per-recording means. They are sensitive to the two largest winners.

### Exits — keep the reference profile

The adaptive rule watched for a 20% surge within 30 seconds after entry. For the next 30 seconds after a qualifying surge, a weakening five-second candle and a break of the previous candle's low by both trade and bid could trigger a sale after the first trim.

| Exit after the first sale | Combined net |
|---|---:|
| Existing one-minute trail | $1,172.69 |
| Exit the remainder on the adaptive signal | $533.41 |
| Sell another 10% of the original position, trail 40% | $1,044.34 |
| Sell another 20%, trail 30% | $915.66 |
| Sell another 30%, trail 20% | $785.61 |
| Sell another 20% with a higher 30% surge threshold | $1,005.14 |

The 50/20/30 split improved SEAT by $22.39 and EZGO by $11.57 on average. It cost $193.98 on SVRE and $91.64 on TRUG. Removing both runners changed the comparison from $275.78 to $304.38 in favor of the split. The worst individual replay stayed at −$125.23. A smaller second sale reduced the cost of exiting early. None of the tested splits beat the reference across all ten.

Defer the second sale and adaptive stop. Stronger reversal confirmation and minimum holding times up to 60 seconds also cut into the larger winners. Revisit with fresh recordings that include both sustained runs and sharp reversals.

### Entry filters and other exit tests

These were separate comparisons with different timing samples. Compare each candidate with its own baseline.

| Experiment | Finding and decision |
|---|---|
| Automation → Exit → Trailing candles, 1 minute to 5 seconds | EZGO improved from −$8.65 to +$52.91 over 102 timings. In a 21-timing comparison, SVRE fell from $532 to $110 and TRUG from $362 to $128. Keep 1 minute. |
| Pause entries for 60 seconds after a loss | EZGO improved from −$8.65 to +$1.62 and its worst result improved from −$125.23 to −$69.06. SEAT missed profitable entries. A blanket delay was deferred. The broader follow-up above led to separate loss and profit settings. |
| Reject runs above 30% in the 60-second lookback | EZGO improved to +$10.77 from −$8.65. GNLN fell from +$46 to −$27 in the smaller cross-check. Investigate late entries separately. |
| Automation → Filters → Max spread (%), 1.5 to 0.8 | Helped EZGO, but filtered out winners on TRUG and NRSN. Keep the wider reference setting. |
| Automation → Filters → Chop filter | Setting the filter to Always hurt EZGO. Off and After a loss matched on EZGO. EHGO rarely filled under any mode. Keep After a loss and see the [earlier six-recording comparison](AUTOMATION.md#six-recording-check). |
| Automation → Filters → Histogram rising, or Exit → First target (R) at 0.6 | Tested separately on EZGO. Both underperformed the 1R reference with Histogram rising off. No change. |
| Automation → Exit → Sell at target (%) at 25 instead of 50 | Earlier 200 ms tests on HIHO and DDC showed no improvement. Repeat across a broader sample before changing the first trim. |
| Simultaneous five-second and one-minute entries | Earlier shared-position tests with a 300-second minute-signal lookback hurt SEAT in all 21 timings. A 60-second lookback improved nine, but small early fills still blocked larger SVRE entries. Defer. |

### Position sizing — explain the constraint first

Across 853 simulated entries in the main comparison, risk determined the order size 813 times, the share cap 40 times and the dollar cap zero times. Displayed liquidity reduced 208 fills after sizing. These counts include repeated timings.

| Automation → Risk → Risk budget ($) | Median shares requested | Median shares filled |
|---|---:|---:|
| $50 | 621 | 502 |
| $60 | 745 | 600 |
| $75 | 931 | 746 |
| $100 | 1,242 | 885 |

At $100, doubling the other caps to 4,000 shares and $6,000 left the median fill at 885. The worst single simulated trade went from −$76.70 at $50 to −$153.39 at $100. The budget estimates loss at the planned exit. A worse fill can exceed it. Prioritize the sizing explanation over a multiplier.

### Entry filters — 26 December 2026

Keep the reference settings below. These 0.14.16 comparisons use the ten recordings and 42 paired timings per recording described above. Each row changes one **Automation → Filters** control unless indicated. The reference combined mean net was $1,172.69.

| Control and reference value | Alternative combined net | Interpretation |
|---|---|---|
| Room to HOD (R, 0 off) — off | 0.1R $628.92, 0.25R $602.95, 0.5R $536.86, 1R $277.16 | Even 0.1R cut SVRE from $570.65 to $92.40. At 0.25R the total excluding SVRE and TRUG also fell, from $275.78 to $184.33. |
| Room to half dollar (c, 0 off) — off | 1¢ $1,173.16, 2¢ $1,164.75, 3¢ $1,098.05, 5¢ $1,094.43, 10¢ $1,117.33 | The 1¢ gain was only $0.47. It helped DDC and hurt EZGO and TRUG. At 300 ms and 1¢ slippage per side it gained $4.50 over the matched stressed baseline. Retest on fresh symbols. |
| MACD above zero — off | On $1,161.01 | Only EZGO changed. The zero check can exclude early recoveries while MACD is still negative. |
| MACD above signal — on | Off $1,071.82, zero check alone $1,060.14 | Removing the signal check added losing trades on HIHO and PMAX. The worst single replay fell from −$125.23 to −$241.81. |
| Above session VWAP and Above EMA 9 — both on | Either off or both off $1,172.69 | All 853 simulated fills matched the reference trade for trade. The sample provides no evidence either way. Test pullbacks reclaiming these levels from below. |

MACD uses the 12- and 26-period EMAs of completed minute closes. Its signal is the nine-period EMA of MACD. A positive histogram means MACD exceeds the signal, even when both are negative. The HOD room check applies below the high known at the start of the entry candle. The half-dollar test measures from the buy limit to the next $0.50 increment above the last trade, including whole dollars.

### Follow-up on FRSX, CRE and TWG — 26 December 2026

Three separate 8 December recordings, using the 0.14.16 reference profile and 42 paired timings per ticker. These are additional checks outside the earlier ten-recording totals. Times are Eastern. Figures are mean simulated net USD for each recording.

| Ticker | Reference | 300 ms delay and 1¢ slippage per side | Five-second trail | MACD above signal off |
|---|---:|---:|---:|---:|
| FRSX | −15.34 | −30.75 | +2.08 | −15.34 |
| CRE | 0.00 | 0.00 | 0.00 | +32.40 |
| TWG | +20.29 | +18.63 | +4.35 | +20.29 |

- **Repeat entries.** FRSX took a losing entry at 07:42–07:43 in every timing. Counting only the first closed trade in each replay raised FRSX to +$14.72. The same calculation on the earlier ten recordings reduced combined net from $1,172.69 to $518.96, mainly on SVRE and SEAT. Keep continuous monitoring as the reference. For the late-entry experiment, separate repeat attempts at the same level from fresh runs.
- **MACD and distance from the high.** CRE had no reference entries. Disabling the signal check admitted one profitable setup around 06:57, much earlier than the 09:05 move near $3.80. At that price the stock was about 12.2% below the $4.33 session high, outside the 10% maximum. Keep testing recoveries on fresh recordings before relaxing filters.
- **Exits.** The faster trail helped FRSX but hurt TWG. All 42 reference TWG replays entered at $3.12 and finished positive. Keeping the one-minute trail remains the working choice.

### Heavy red volume bars — 26 December 2026

**Defer automatic blocking.** Test a Shadow-only flag on fresh recordings first. Verify the panel colors against the chart at matching timestamps. The chart's exact preset was unconfirmed. For this test a volume bar was red if its close was below the preceding close, even if it closed above its own open. Its entire volume counted. This measures price direction alongside activity, without identifying which side initiated trades.

An isolated 0.14.16 replay experiment used the reference settings including MACD above signal. All 13 historical recordings above used 42 paired timings each. A heavy bar had at least 1.5× the mean volume of the ten completed same-session bars preceding the test window. Only completed bars counted. The window had to be consecutive. Missing history allowed entry. A block skipped the entry and left monitoring active.

| Entry rule | Sum of per-recording mean net USD |
|---|---:|
| Reference | 1,177.63 |
| Block on 2 of 3 heavy red five-second bars | 1,183.30 |
| Block on 2 of 3 heavy red ten-second bars | 684.25 |
| Block on 2 of 3 heavy red one-minute bars | 678.35 |
| Block on the last two one-minute bars both heavy and red | 1,133.31 |
| Block on 3 of 5 heavy red one-minute bars | 1,217.62 |

The 3-of-5 rule changed only EZGO (+$24.04), FRSX (+$15.35) and TWG (+$0.60). Combined net improved from $835.70 to $884.31 at 300 ms delay and 1¢ slippage per side. Results were sensitive to the volume threshold. On SVRE alone, lowering 1.50× to 1.45× caught a 1.474× bar and cut average net from $570.65 to $12.59. Defining red by close below open instead also reversed the overall result ($1,163.22 at 1.50×). Treat these as exploratory comparisons. Record the qualifying bars, blocked winners and avoided losses on independent sessions before choosing a threshold.

### Minimum run and repeat losses — 26 December 2026

**Shadow candidate for 0.14.17.** In Automation → Entry, raise **Minimum run (%)** from 5 to 8 and keep **Run lookback (seconds)** at 60. Compare both on fresh sessions selected before seeing the outcome. The higher threshold aims to skip weaker moves. Keep the rest fixed for that comparison.

The offline controller replay used 42 paired timings per recording, 5-second entry candles, $50 simulated risk, 3,000-share and $5,000 limits, displayed size and 180 ms delay. Each ticker started flat. Values are summed mean closed P&L in USD after modeled commissions. PEPG still held shares at the baseline cutoff in all timings. The 6–8% variants were flat at the end. The last eight uploads cover three earlier trading dates and were used to choose these settings, so they cannot independently validate the choice.

| Minimum run | First 13 | Next 8 | All 21 | Excluding SVRE, TRUG and SEAT |
|---|---:|---:|---:|---:|
| 5% | 1,190.44 | −264.33 | 926.11 | −167.92 |
| 6% | 1,193.39 | −141.09 | 1,052.30 | −40.59 |
| 7% | 1,127.59 | −131.00 | 996.59 | −39.22 |
| 8% | 1,190.26 | −131.00 | 1,059.26 | 12.83 |

At 8%, average closed trades fell from 36.3 to 26.2 across the set. NCPL, NUWE and PEPG had no fills. HIHO, PXLW and SEAT worsened. Excluding PMAX reduced the improvement from $133.16 to $32.55. With 350 ms delay and 1¢ per side of slippage over eight paired timings, 5% returned $729.50 and 8% returned $910.74. All comparisons reuse the same 21 market paths.

**Proposed experiment, no app change.** Stop opening new positions on the ticker after its first net losing trade in that recording. Truncating each simulated sequence at this point reduced the 5% total to $900.21 but raised the 8% total to $1,168.24. Waiting for two losses produced $996.31 and $1,112.08 respectively. Stopping after any first trade, including a winner, returned $480.86 and $681.19. Test the loss rule separately on fresh sessions and measure missed recoveries as well as avoided losses.

## Premarket coverage after a scanner alert

Shipped in market-recorder 1.3. One alert per symbol and date with a fixed 30-minute tail can miss later moves or include opening trades. The scanner now defaults to an exclusive 09:30 ET end. Offline boundary tests cover summer and winter dates and reopening shorter windows. Next, compare the first 30 minutes and later entries on the same alerts with identical replay settings.

## Stop width relative to the price run

Shipped as an optional filter in 0.14.20. Automation → Risk → Max stop / run (%, 0 off) defaults to 0. A cap of 40 skips setups risking more than two fifths of the preceding move. In the exploratory replay it improved five of 34 historical recordings on average and left the rest unchanged. The larger scanner sample still lost money. Compare 0 and 40 on new sessions and count later entries as well as missed winners.

### Scanner and concurrent monitoring · 0.14.21 preview

A single manual symbol misses overlapping setups. The Scanner preview ranks local snapshots by gain from close, monitors up to three qualifying names and can run separate Shadow simulations against recorder feeds. The normal ticket and Automation are independent. An alert alone cannot place orders. The provisional 60-second HOD setting is adjustable. Test fresh versus stale data, same-second alerts, rank churn, feed pacing and whether warming up before an alert helps capture the first pullback. Compare top 1, 3 and 5 on future sessions at equal portfolio risk. Independent simulated P&L does not model a shared account. No scanner-driven broker execution.

### Scanner priority · 0.15.0 preview

The previous ranking could leave a qualifying rank-four HOD alert without a subscription. Scanner now has its own button, separate alerts and gainers tables and optional recording and Shadow. Timely eligible alerts outrank idle gainers. Synthetic tests cover replacement, pinned positions, initial history, stale observations and monitoring without a writer. Verify live slot churn, Last pacing and missed setups during warm-up. Compare the default 60-second HOD gate against other windows before changing it.

### Scanner visibility · 0.15.1 preview

Two short sessions alternated between qualifying fifth-place stocks without fresh HOD observations. Earlier recordings could not explain rejections for higher ranks. Show pre-HOD monitoring explicitly and log the first rejection for each ranked candidate on change. Keep ranking rules unchanged. Verify that the hover area, scrollbar, resizing and tooltip delay work on Windows and compare selection events against the dashboard.

### Scanner coverage · 0.15.2 preview

An empty watchlist split one run into three recordings, leaving gaps exactly when rejection evidence was needed. Keep a single recording open across idle periods, record filters and both sets of metrics, and show current thresholds in the tables. The eligibility rules are unchanged. Verify that a no-match interval followed by a fresh passing candidate uses one folder from start to stop.

### Scanner capacity · 0.15.3 preview

With four qualifying symbols and three slots, a fresh HOD observation temporarily displaced a higher-ranked symbol. Expiry reversed the swap even though all four still qualified. Separate capacity from rank eligibility and default to five feeds. Synthetic sessions cover five and ten slots. Verify broker capacity and background warning behavior on Windows before increasing concurrency further.

### Unattended scanner sessions · 0.15.4 preview

Offline dashboard rows blocked starting a morning capture in advance. Allow an empty recording while connected to the broker. Recover interrupted standalone Scanner runs on the original connection and make gaps visible by splitting recording folders. Synthetic tests cover delayed dashboard data, loss and cooldown preservation, a refused retry followed by sync, Stop and manual disconnect. Verify an overnight transition with Firefox and a logged-in paper session, checking fresh subscriptions and timestamps across all segments.

### Scanner selection and cutoff · 0.15.5 preview

Two intervals of duplicate simulated coverage showed that manual and standalone ticker ownership need priority. Release those symbols immediately and record incomplete simulations. Add cumulative share-volume filtering alongside relative volume to distinguish thin feeds from active moves. A scheduled Eastern stop bounds overnight recording without requiring an operator at the open. Synthetic tests cover selection, transfer, missing volume and clock transitions. Check the displayed volume against the dashboard and verify recording completion at the next scheduled cutoff. Earlier scanner snapshots lack cumulative volume for a retrospective threshold comparison.

### Scanner priority refinement · 0.15.6 preview

Arming a ticker can mean watching for a setup. Keep recording until an actual account position appears or standalone Automation takes over. Synthetic checks exercise arming, working orders, position open and close, and pinned Automation. The HOD table gains space by keeping input guidance in tooltips. Verify the transition on a paper fill and confirm saved volume values remain next to RVOL after reopening.


### Scanner Shadow comparison · 0.16.0 preview

Implemented a separate premarket squeeze simulation on the scanner's existing feeds to measure whether short breakouts add opportunities missed by pullbacks. The exploratory comparison on 472 historical windows improved the original squeeze from 31 winners in 130 fills to 34 in 121 after skipping signals with two or more exhaustion warnings. A few outsized moves dominated the outcome. The same filter removed too many pullback winners, so Pullback stays unchanged. Compare matched monitoring periods, net after fees, missed entries and unfinished positions on new observations. Check sensitivity to removing the biggest winners. Keep the one-fill rule during this test.


### Account-specific opening restrictions · 0.16.1 preview

Implemented entry checks using the repeated ineligibility reasons in the existing contract details response. Shadow could otherwise simulate positions the broker would reject. The offline decoder found explicit restrictions for seven of 46 symbols in 242 recorded responses. Tests cover repeated reasons, trading modes, exit handling and scanner replacement. Verify the NT tooltip against the broker on Paper and check that restarting monitoring refreshes exclusions.
