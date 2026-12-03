# 3.4 data, worked out from a login capture

AleXu224's upstream data was still for 3.3 when 3.4 launched, so the 3.4 layout was worked out from a raw
capture of one login (Record raw capture) plus the last good 3.3 export as the answer key:

- `decode.py <raw_capture.json> <session_key_hex>`: KCP reassembly and decryption (session key from the log line
  "session: derived ... session_key=").
- Field numbers and XOR masks were found by matching decoded values against the export (disc item IDs, stat IDs,
  levels, phases, skill levels, equipped engines and discs). `gen34.py` writes the resulting
  `datamine.json` / `nap.json` / `manifest.json` (version 3.4).
- `validate.py` decodes the capture with only those generated files and compares with the export.
  Result: all 46 agents (2 Mindscapes gained since), 63/66 engines and 568/578 discs identical incl. wearers;
  the rest are real changes (re-equipped / salvaged).

Only the login lists are covered; the in-session sync notification isn't, so "Save updated export" won't count
changes on 3.4 until it is (log out and back in for fresh data). The region keys didn't change in 3.4.
The scripts use the paths of the session they were written in; adjust before reuse.
