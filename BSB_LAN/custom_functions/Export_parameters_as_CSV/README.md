# BSB-LAN CSV export

Exports the current values of all parameters (or selected categories) as a CSV file, e.g. for a spreadsheet or to document the settings of a heating system.

Unlike the other custom functions, this is not code that is compiled into BSB-LAN. It is a single HTML page that runs in the browser. BSB-LAN already provides all of this as JSON (`/JK=ALL`, `/JK=<x>` and `/JQ=<x>,<y>,...`). This page only uses these URL commands and converts the result in the browser, so it doesn't need any change to the firmware and doesn't use any additional program memory.

## Installation

1. Copy `csv-export.html` to the `/bsb-web/` directory on your BSB-LAN storage (using the file upload facility at `http://bsb-lan.local:8080`, if available).
2. Open `http://bsb-lan.local/bsb-web/csv-export.html` in your browser. Include your passkey in the URL before `bsb-web/` if configured.

BSB-LAN lets the browser cache files from `/bsb-web/` for seven days. If you replace the file with a newer version, reload the page while bypassing the cache (Ctrl+F5 / Cmd+Shift+R).

## Usage

Select the categories and click *Export*. Each parameter is queried from the heating system, in batches of eight (like the default dashboard). Depending on the number of parameters, this takes a few minutes (about two minutes for 365 parameters on an LPB controller). *Stop* cancels the export.

The file `BSB-LAN-parameters-<date>.csv` uses a semicolon as separator and UTF-8 with BOM, so it opens directly in common spreadsheet programs. Values are written exactly as BSB-LAN returns them (decimal point, no conversion).

| Column | Content |
| --- | --- |
| `Category` | Category name |
| `Parameter` | Parameter number |
| `Name` | Parameter name |
| `Value` | Value as returned by `/JQ` |
| `Unit` | Unit |
| `Description` | Text of the value for option lists, e.g. `Automatic` |
| `Access` | `rw` writeable, `ro` read-only, `wo` write-only (as currently set in BSB-LAN) |
| `Error` | `0` if the value was read, otherwise the BSB-LAN error code (e.g. `7` = parameter not supported) |
