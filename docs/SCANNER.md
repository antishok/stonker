# Scanner preview · 0.14.21

Open **Market recorder → Scanner**. Preview works without a broker connection. The scanner ranks by gain from close and is independent of the main ticker, buying hotkeys and the execution setting in Automation.

## Connect

1. Extract the Windows build into a writable folder. Copy your existing stonker.ini beside stonker.exe if you want your existing settings in a separate test install.
2. Run tools/scanner/install.cmd once from its permanent location. It registers the Firefox native messaging manifest for the current Windows user. Run it again after moving the folder. Use uninstall.cmd to remove the registration.
3. Load the separately supplied private Firefox add-on v0.3. Remove the previous temporary version first. Refresh the dashboard. Keep one dashboard open with both panels visible. The extension icon appears in the address bar on the dashboard. Temporary installations last until Firefox exits.
4. Check **Firefox connected** and compare the first five symbols. The popup bridge status confirms delivery to the helper only. The Scanner window confirms receipt in stonker.

The bridge uses Windows session-local shared memory. Only the top ten symbols, market metrics, news flags and times of recent HOD observations cross it. It does not receive account data, page URLs, credentials or order instructions. Local processes in the same session can provide input, so treat the data as untrusted. The public repo contains the Windows side only.

## Use

**Record** starts the normal market recorder on the first three qualifying symbols. It follows rank and eligibility changes. The manual recorder and Scanner share slots. A busy manual recording prevents scanner start. The ticket and its own automation recording remain independent. If nothing qualifies, the scanner waits. Hiding the window leaves it running. **Stop** ends scanner capture and any simulations, including unfinished ones. It does not stop separate main-window automation.

**Record + Shadow** adds a separate simulation per contract. It loads saved Automation settings at start, forces Shadow and uses local simulated engines with no broker transport. This works on either account type. Manual actions and separately started Automation retain their own execution settings. Scanner cannot start Paper or Live orders. A simulated open position keeps its slot and exit logic if it drops out of rank. Each symbol has its own loss budget and cooldown. There is no shared portfolio budget. Net is realized P&L minus fees since that slot opened. Re-entering the watchlist starts fresh indicators and display statistics.

The default filters are rank 1–5, price $2–20, float up to 10 million shares, daily RVOL at least 5 and gain from close at least 10%. Missing float or daily RVOL fails the filter. **News 0/1** defaults to 0. Set 1 to require a visible news flag of any age. A flag does not establish that a headline caused the move. Edit filters before starting. They save when starting.

**HOD sec** defaults to 60. A qualifying stock subscribes and warms up immediately. Only a new HOD alert observed after admission opens the entry window. Repeated alerts extend it. Set 0 to remove the gate. Entries still require a live book, warm history, broker clock, fresh trades and a strategy signal. The initial table is history. A browser snapshot older than four seconds pauses new admissions and simulated entries. Existing streams stay subscribed. A heartbeat confirms browser communication only. It cannot establish upstream data freshness. Disconnecting IBKR ends the session.

## Verify

Start **Record** and confirm the active feeds in Market recorder. Change the main ticket and confirm the monitored symbols stay put. Close the dashboard and check for a stale status. Stop, then reopen the dashboard and try **Record + Shadow**. Watch the feed line change from warming up to warm. **Open folder** shows the session under Recordings beside stonker.exe. Check session.txt for scanner=1 and symbols_at_us, market.tsv for market events and scanner.tsv for selection metrics, HOD observation milliseconds, decisions and simulated fills. Do not count open simulations as closed trades.

## Local protocol

The helper accepts a length-prefixed Firefox native message containing an ASCII JSON string. S1, UTC epoch milliseconds, row count (1–10), then each row in descending gain order, separated by spaces. Row fields are symbol, price, float shares, daily relative volume, percent gain, news 0/1 and the latest qualifying HOD receipt epoch milliseconds (0 for none). Missing float or relative volume uses -1. An empty message clears availability. See src/scanner/feed.hpp for validation.
