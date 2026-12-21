# BSB-LAN Dashboard

A lightweight, responsive overview of your heating system, with live values, parameter controls and historical charts. Runs directly on BSB-LAN without external libraries or internet access.

![BSB-LAN Dashboard](dashboard.png)![BSB-LAN Dashboard-Detail](dashboard-detail.png)

## Installation

1. Copy `dashboard.html` and `dashboard.txt` to the `/bsb-web/` directory on your BSB-LAN storage (using the file upload facility, if available).
2. Edit `dashboard.txt` to match your heating system and controller.
3. Open `http://bsb-lan.local/bsb-web/dashboard.html` in your browser. Include your passkey in the URL before `bsb-web/` if configured.

## Configuration

The supplied configuration contains example parameter numbers for Siemens controllers. Verify them against your controller's parameter list.

- `enabled = 1` shows a component; `0` hides it.
- `name` sets its displayed title.
- Parameter references use BSB-LAN notation, e.g. `8700` or `8326!1` (destination 1). Set a reference to `0` or omit it to hide the parameter.
- Add `custom1`, `custom2`, etc. to include additional parameters in a component's detail view.
- Add `<key>.label` to override a parameter's displayed name, e.g. `custom1.label = Burner starts`.
- Lines beginning with `#` or `;` are comments.

### `[system]`

| Option | Description |
| --- | --- |
| `name` | Dashboard title. |
| `language` | `auto` (browser preference), `en`, `de` or `fr`. Unsupported languages fall back to English. Controller-supplied descriptions remain in the firmware language. |
| `refresh` | Refresh interval in seconds (minimum 60). |
| `allowWrites` | `1` enables editing supported writable parameters; `0` makes the dashboard read-only. Start with `0` when testing. |
| `outsideTemperature` | Current outside temperature (typically 8700). |
| `outsideTemperatureComposite` | Composite outside temperature (typically 8704). Colors the current value orange or blue when more than 1 K above or below this reference. `0` disables coloring. |

### `[solar]`

| Option | Description |
| --- | --- |
| `status` | Solar system status. |
| `collectorTemperature` | Collector temperature. |
| `pumpStatus` | Solar pump status. |
| `storageTemperature` | Solar storage temperature. |
| `dailyYield` / `totalYield` | Daily / cumulative solar energy yield. |

### `[hc1]`, `[hc2]`, `[hc3]`

Configure up to three heating circuits independently.

| Option | Description |
| --- | --- |
| `type` | `radiator` or `floor` (underfloor heating). |
| `status` | Heating circuit status. |
| `operatingMode` | Operating mode. |
| `comfortSetpoint` / `reducedSetpoint` | Comfort / reduced room temperature setting. |
| `roomTemperature` / `roomTemperatureSetpoint` | Actual / target room temperature. |
| `flowTemperature` / `flowTemperatureSetpoint` | Actual / target flow temperature. |
| `heatingCurve` | Heating curve setting. |

### `[distribution]`

Optional common flow and return header. Leave `name` empty for an automatically translated title.

| Option | Description |
| --- | --- |
| `flowTemperature` | Common flow temperature (8950). |
| `flowTemperatureSetpoint` | Common flow temperature target (8951). |
| `returnTemperature` | Common return temperature (8952). |

### `[generator]`

| Option | Description |
| --- | --- |
| `type` | `gas`, `oil`, `heatpump`, `pellet`, `wood`, `electric` or `generic`. |
| `status` | Heat generator status. |
| `temperature` / `temperatureSetpoint` | Actual / target generator temperature. |
| `returnTemperature` | Generator return temperature. |
| `burnerModulation` | Relative output or burner modulation. |
| `cop` | Heat pump coefficient of performance, if available. |
| `custom1` | Example slot for an additional parameter. |

### `[dhw]`

| Option | Description |
| --- | --- |
| `status` | Domestic hot water status. |
| `operatingMode` | DHW operating mode. |
| `temperature` | Actual DHW temperature. |
| `comfortSetpoint` / `reducedSetpoint` | Comfort / reduced DHW temperature setting. |

### `[buffer]`

| Option | Description |
| --- | --- |
| `status` | Buffer tank status. |
| `temperatureTop` / `temperatureBottom` | Upper / lower buffer tank temperature. |

## Usage

Click a component to view its parameters, historical charts and (if enabled and supported by the controller) editing controls. Logging must be enabled in BSB-LAN for charts to appear. Configure the desired parameters in BSB-LAN's logging settings; no separate dashboard logging configuration is needed.

Historical charts support 24 hours, 3, 7 and 30 days. Sparklines show recent history where space permits. Log entries without a destination suffix are interpreted as destination 0; non-zero destinations must be recorded using `!destination` notation.
