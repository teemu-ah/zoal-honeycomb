import * as React from 'react';
import {pkg} from '../models';
import {
  Box,
  Card,
  Chip,
  Stack,
  TextField,
  Typography
} from "@mui/material";

interface TrimWheelConfigurationProps {
  trimWheels?: pkg.TrimWheels;
  editable?: boolean;
  onTrimWheelsChange?: (nextTrimWheels: TrimWheelsEntry | undefined) => void;
}

type TrimWheelsEntry = pkg.TrimWheels;

const DEFAULT_UP_COMMAND = "sim/flight_controls/pitch_trim_up_mech";
const DEFAULT_DOWN_COMMAND = "sim/flight_controls/pitch_trim_down_mech";
const DEFAULT_SENSITIVITY = 23;
const DEFAULT_WINDOW_MS = 500;
const DEFAULT_DATAREF = "sim/cockpit2/controls/elevator_trim";
const DIRECT_FIELDS = [
  {key: "min_trim", label: "Minimum Trim", defaultValue: -1},
  {key: "max_trim", label: "Maximum Trim", defaultValue: 1},
  {key: "full_turns", label: "Full Turns", defaultValue: 10},
  {key: "detents_per_rotation_up", label: "Detents per Rotation Up", defaultValue: 24},
  {key: "detents_per_rotation_down", label: "Detents per Rotation Down", defaultValue: 24},
] as const;
type DirectNumberField = typeof DIRECT_FIELDS[number]["key"];

const NUMBER_FIELD_SX = {
  "& input[type=number]": {
    appearance: "textfield",
    MozAppearance: "textfield",
  },
  "& input[type=number]::-webkit-outer-spin-button, & input[type=number]::-webkit-inner-spin-button": {
    WebkitAppearance: "none",
    margin: 0,
  },
};

function sanitizeTrimWheels(entry: TrimWheelsEntry): TrimWheelsEntry | undefined {
  const normalized: TrimWheelsEntry = {...entry};

  const upCmd = (normalized.up_cmd || "").trim();
  if (upCmd === "") {
    delete normalized.up_cmd;
  } else {
    normalized.up_cmd = upCmd;
  }

  const downCmd = (normalized.down_cmd || "").trim();
  if (downCmd === "") {
    delete normalized.down_cmd;
  } else {
    normalized.down_cmd = downCmd;
  }

  const dataref = (normalized.dataref || "").trim();
  if (dataref) normalized.dataref = dataref;
  else delete normalized.dataref;
  if (!normalized.mode || normalized.mode === "command") delete normalized.mode;
  for (const {key} of DIRECT_FIELDS) {
    if (normalized[key] === undefined) delete normalized[key];
  }

  if (
    typeof normalized.sensitivity !== "number"
    || Number.isNaN(normalized.sensitivity)
    || !Number.isFinite(normalized.sensitivity)
    || normalized.sensitivity <= 0
  ) {
    delete normalized.sensitivity;
  }

  if (
    typeof normalized.window_ms !== "number"
    || Number.isNaN(normalized.window_ms)
    || !Number.isFinite(normalized.window_ms)
    || normalized.window_ms <= 0
  ) {
    delete normalized.window_ms;
  } else {
    normalized.window_ms = Math.round(normalized.window_ms);
  }

  if (Object.keys(normalized).length === 0) {
    return undefined;
  }

  return normalized;
}

function DirectNumberInput(props: {
  label: string;
  value?: number;
  defaultValue: number;
  defaultLabel?: string;
  invalid: boolean;
  editable?: boolean;
  onChange: (value: string) => void;
}) {
  const [draft, setDraft] = React.useState(props.value === undefined ? "" : String(props.value));
  const focused = React.useRef(false);
  React.useEffect(() => {
    if (!focused.current) setDraft(props.value === undefined ? "" : String(props.value));
  }, [props.value]);
  const incomplete = draft !== "" && (draft.trim() === "" || !Number.isFinite(Number(draft)));

  return <TextField
    size="small"
    label={props.label}
    type="text"
    inputProps={{inputMode: "decimal"}}
    value={draft}
    onFocus={() => { focused.current = true; }}
    onChange={(event) => {
      const next = event.target.value;
      setDraft(next);
      if (next === "" || (next.trim() !== "" && Number.isFinite(Number(next)))) props.onChange(next);
    }}
    onBlur={() => {
      focused.current = false;
      if (incomplete) setDraft(props.value === undefined ? "" : String(props.value));
    }}
    disabled={!props.editable}
    error={props.invalid || incomplete}
    sx={{width: 210, ...NUMBER_FIELD_SX}}
    helperText={incomplete ? "Enter a valid number" : props.invalid
      ? "Check the trim range and positive values" : `${props.defaultLabel ?? "Default"}: ${props.defaultValue}`}
  />;
}

export default function TrimWheelConfiguration(props: TrimWheelConfigurationProps) {
  const trimWheels = props.trimWheels || {};
  const directMode = trimWheels.mode === "dataref";

  const effectiveUpCommand = (trimWheels.up_cmd || "").trim() || DEFAULT_UP_COMMAND;
  const effectiveDownCommand = (trimWheels.down_cmd || "").trim() || DEFAULT_DOWN_COMMAND;
  const effectiveSensitivity = typeof trimWheels.sensitivity === "number" && trimWheels.sensitivity > 0
    ? trimWheels.sensitivity
    : DEFAULT_SENSITIVITY;
  const effectiveWindowMs = typeof trimWheels.window_ms === "number" && trimWheels.window_ms > 0
    ? trimWheels.window_ms
    : DEFAULT_WINDOW_MS;

  const updateField = (field: keyof TrimWheelsEntry, rawValue: string) => {
    if (!props.editable || !props.onTrimWheelsChange) {
      return;
    }

    const next: TrimWheelsEntry = {...trimWheels};

    if (field === "sensitivity") {
      const parsed = Number(rawValue);
      next.sensitivity = rawValue === "" || Number.isNaN(parsed) ? undefined : parsed;
    } else if (field === "window_ms") {
      const parsed = Number.parseInt(rawValue, 10);
      next.window_ms = rawValue === "" || Number.isNaN(parsed) ? undefined : parsed;
    } else if (DIRECT_FIELDS.some(({key}) => key === field)) {
      const parsed = Number(rawValue);
      next[field as DirectNumberField] = rawValue === "" || !Number.isFinite(parsed) ? undefined : parsed;
    } else if (field === "up_cmd" || field === "down_cmd" || field === "dataref" || field === "mode") {
      next[field] = rawValue;
    }

    props.onTrimWheelsChange(sanitizeTrimWheels(next));
  };

  return (
    <Box sx={{p: 1.25, overflowY: "auto", flex: 1}}>
      <Card
        variant="outlined"
        sx={{
          borderRadius: 2.5,
          borderColor: "rgba(138, 170, 197, 0.34)",
          backgroundColor: "rgba(12, 22, 33, 0.72)",
          p: 1.4
        }}
      >
        <Stack spacing={1.2}>
          <Stack direction="row" spacing={1} sx={{flexWrap: "wrap", rowGap: 1}}>
            <Typography variant="h6" sx={{fontWeight: 700, color: "rgba(229, 244, 255, 0.96)"}}>
              Trim Wheel Behavior
            </Typography>
            {!directMode && <Chip
              label={`Sensitivity: ${effectiveSensitivity}`}
              size="small"
              sx={{
                color: "#d9f0ff",
                border: "1px solid rgba(152, 207, 247, 0.35)",
                backgroundColor: "rgba(29, 73, 108, 0.36)"
              }}
            />}
            {!directMode && <Chip
              label={`Window: ${effectiveWindowMs} ms`}
              size="small"
              sx={{
                color: "#d9f0ff",
                border: "1px solid rgba(152, 207, 247, 0.35)",
                backgroundColor: "rgba(29, 73, 108, 0.36)"
              }}
            />}
          </Stack>

          <TextField
            select
            SelectProps={{native: true}}
            label="Trim Mode"
            size="small"
            value={directMode ? "dataref" : "command"}
            onChange={(event) => updateField("mode", event.target.value)}
            disabled={!props.editable}
          >
            <option value="command">Commands</option>
            <option value="dataref">Direct Dataref</option>
          </TextField>

          {directMode ? <>
            <Typography variant="body2" sx={{color: "rgba(199, 222, 241, 0.8)", textAlign: "left"}}>
              Each Begin event changes trim by (maximum - minimum) / detents / full turns.
              Leave fields blank for defaults.
            </Typography>
            <TextField
              size="small"
              label="Trim Dataref"
              value={trimWheels.dataref || ""}
              onChange={(event) => updateField("dataref", event.target.value)}
              fullWidth
              disabled={!props.editable}
              helperText={`Default: ${DEFAULT_DATAREF}; must be a writable float dataref.`}
            />
            <Stack direction="row" spacing={1.2} sx={{flexWrap: "wrap", rowGap: 1}}>
              {DIRECT_FIELDS.map(({key, label, defaultValue}) => {
                const value = trimWheels[key];
                const minimum = trimWheels.min_trim ?? -1;
                const maximum = trimWheels.max_trim ?? 1;
                const invalid = (key === "min_trim" || key === "max_trim")
                  ? minimum >= maximum
                  : value !== undefined && value <= 0;
                return <DirectNumberInput
                  key={key}
                  label={label}
                  value={value}
                  defaultValue={defaultValue}
                  defaultLabel={key === "full_turns" ? "Default (C172)" : undefined}
                  onChange={(next) => updateField(key, next)}
                  editable={props.editable}
                  invalid={invalid}
                />;
              })}
            </Stack>
          </> : <>
          <Typography variant="body2" sx={{color: "rgba(199, 222, 241, 0.8)", textAlign: "left"}}>
            Configure the command pair and acceleration curve for the Bravo trim wheel. Leave any field blank to use defaults.
          </Typography>

          <TextField
            size="small"
            label="Trim Up Command"
            value={trimWheels.up_cmd || ""}
            onChange={(event) => updateField("up_cmd", event.target.value)}
            fullWidth
            disabled={!props.editable}
            helperText={`Default: ${DEFAULT_UP_COMMAND}`}
          />

          <TextField
            size="small"
            label="Trim Down Command"
            value={trimWheels.down_cmd || ""}
            onChange={(event) => updateField("down_cmd", event.target.value)}
            fullWidth
            disabled={!props.editable}
            helperText={`Default: ${DEFAULT_DOWN_COMMAND}`}
          />

          <Stack direction="row" spacing={1.2} sx={{flexWrap: "wrap"}}>
            <TextField
              size="small"
              label="Sensitivity"
              type="number"
              value={typeof trimWheels.sensitivity === "number" ? trimWheels.sensitivity : ""}
              onChange={(event) => updateField("sensitivity", event.target.value)}
              disabled={!props.editable}
              sx={{width: 180, ...NUMBER_FIELD_SX}}
              helperText={`Default: ${DEFAULT_SENSITIVITY}`}
            />
            <TextField
              size="small"
              label="Window (ms)"
              type="number"
              value={typeof trimWheels.window_ms === "number" ? trimWheels.window_ms : ""}
              onChange={(event) => updateField("window_ms", event.target.value)}
              disabled={!props.editable}
              sx={{width: 180, ...NUMBER_FIELD_SX}}
              helperText={`Default: ${DEFAULT_WINDOW_MS}`}
            />
          </Stack>

          <Typography variant="caption" sx={{textAlign: "left", color: "rgba(173, 204, 229, 0.75)"}}>
            Higher sensitivity sends more repeated commands when the wheel is turned quickly. Window defines how long acceleration is active.
          </Typography>

          <Stack spacing={0.3}>
            <Typography variant="caption" sx={{textAlign: "left", color: "rgba(173, 204, 229, 0.75)"}}>
              Effective Up Command: {effectiveUpCommand}
            </Typography>
            <Typography variant="caption" sx={{textAlign: "left", color: "rgba(173, 204, 229, 0.75)"}}>
              Effective Down Command: {effectiveDownCommand}
            </Typography>
          </Stack>
          </>}
        </Stack>
      </Card>
    </Box>
  );
}
