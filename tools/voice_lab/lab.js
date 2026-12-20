"use strict";

const $ = id => document.getElementById(id);
const has = (object, key) => Object.hasOwn(object, key);
const engines = {
  formant: "Formant",
  psola: "PSOLA",
  pico: "PicoTTS",
  espeak: "eSpeak NG",
  phoneme: "PhonemeVocoder",
  diphone: "DiphoneVocoder",
  "diphone-v1": "DiphoneVocoder v1",
};
const effects = {none: "Bypass", voclib: "voclib", codec2: "Codec2", lpc: "LPC10 / Soundpipe",
  granular: "Granular synthesis",
  frequency_shift: "Frequency Shifter",
  wavefold: "Wavefolding",
  feedback_delay: "Feedback Delay",
  amplitude_mod: "Amplitude Modulation",
  sample_hold: "Sample & Hold",
  phase_distortion: "Phase Distortion",
  daisy_autowah: "DaisySP Auto-Wah",
  daisy_chorus: "DaisySP Chorus",
  daisy_decimator: "DaisySP Decimator / Bitcrusher",
  daisy_flanger: "DaisySP Flanger",
  daisy_overdrive: "DaisySP Overdrive",
  daisy_pitch_shift: "DaisySP Pitch Shifter",
  daisy_phaser: "DaisySP Phaser",
  daisy_reverb: "DaisySP ReverbSC",
};
const notes = {
  espeak: "Local eSpeak NG voices and variants. Free mode.",
  formant: "Formant and phoneme controls are available in Free and Rhythm.",
  psola: "PSOLA uses recorded phonemes. Voicing and F0 controls act on voiced material. Modifiers depend on the target sound.",
  pico: "Pico uses the pinned en-US voice. Rhythm and individual phoneme controls are unavailable. Limit 127 UTF-8 bytes.",
  phoneme: "Whole phrase with recorded phonemes. Rhythm, independent F0 and individual phoneme controls are unavailable.",
  diphone: "Whole phrase with recorded diphones. Rhythm, independent F0 and individual phoneme controls are unavailable.",
  "diphone-v1": "Experimental joins with vowel alignment and short consonant transitions. Use Free mode.",
};
const labels = {
  pitch_hz: "Pitch (Hz, 0 = voice)", speed: "Speed ×", duration_ms: "Duration (ms, 0 = auto)",
  volume: "Gain ×", voicing: "Voicing ×", f0_start_ratio: "F0 start ×", f0_mid_ratio: "F0 middle ×",
  f0_end_ratio: "F0 end ×", modifier: "Modifier",
  crossfade: "Crossfade", crossfade_ms: "Crossfade (ms)", fadeout_ms: "Fade-out (ms)",
  unit_pitch_hz: "Unit resampling (0 = native)", unit_duration_ms: "Unit limit (ms, 0 = auto)", pitch_percent: "Pitch (%)",
  rate_percent: "Rate (%)", gain_percent: "Gain (%)", grid_ticks: "Grid", bpm: "BPM",
};
const choices = {
  beats: [1, 2, 4, 8, 12, 16].map(value => [value, value]),
  grid_ticks: [[1, "Sixteenth"], [2, "Eighth"], [4, "Quarter"]],
  pattern: ["Words", "Syllables", "Whole", "Sparse"].map((name, value) => [value, name]),
};
const compactKeys = ["pitch_hz", "mouthScale", "throatScale",
  "spectralTilt", "voicing", "speedScale", "modifier"];
const compactFixed = {enableF4: true, overlapMs: 0, jitterPct: 0, shimmerPct: 0, breathiness: 0.047};
let formantView = "compact";

function compactFormant() {
  return state.engine === "formant" && formantView === "compact";
}

function compactControls(controls) {
  const values = {...defaults(engineFields("formant")), ...compactFixed};
  for (const key of compactKeys) values[key] = controls[key];
  return values;
}

function applyCompact() {
  state.controls = compactControls(state.controls);
  state.phones = {};
  forgetAnalysis();
}

function randomizeVoice() {
  const fields = engineFields("formant");
  // Usually move both formants together, with occasional independent draws.
  const linkResonances = Math.random() < 0.8;
  const mouth = Math.random();
  const throat = linkResonances ? Math.max(0, Math.min(1, mouth + (Math.random() - 0.5) * 0.25))
    : Math.random();
  const draws = {mouthScale: mouth, throatScale: throat, spectralTilt: Math.random(), voicing: Math.random()};
  for (const [key, position] of Object.entries(draws)) {
    const {min, max, step} = fields.find(field => field.key === key);
    const steps = Math.round((max - min) / step);
    state.controls[key] = Number((min + Math.round(position * steps) * step).toFixed(4));
  }
  state.controls.modifier = 0;
  $("name").value = "";
  draw();
  invalidate();
}

const storageKey = "vox01.voiceLab.presets.v1";
const audio = new Audio();
const slots = {a: null, b: null};
let schema, state, latest, renderRequest, phoneRequest, generationRequest, previewTimer, audioUrl;

function status(message, error = false) {
  $("status").textContent = message;
  $("status").dataset.error = error;
}

function usesPhones(engine) {
  return engine === "formant" || engine === "psola";
}

function engineFields(engine) {
  if (engine === "formant") return [...schema.formant, ...schema.phone];
  if (engine === "psola") return schema.phone;
  if (engine === "espeak") return schema.espeak;
  return engine === "pico" ? schema.pico : schema.concat;
}

function defaults(fields) {
  return Object.fromEntries(fields.map(field => [field.key, field.default]));
}

function snapshot() {
  return structuredClone({...state, name: $("name").value.trim()});
}

function refreshButtons() {
  $("wav").disabled = !latest;
  $("play").disabled = !latest;
  $("play-dry").disabled = !latest?.dry;
  for (const slot of ["a", "b"]) {
    $(`capture-${slot}`).disabled = !latest;
    $(`play-${slot}`).disabled = !slots[slot] || slots[slot].text !== state.text;
    $(`label-${slot}`).textContent = slots[slot]?.label || "";
  }
}

function stopAudio() {
  audio.pause();
  audio.removeAttribute("src");
  audio.load();
  if (audioUrl) URL.revokeObjectURL(audioUrl);
  audioUrl = null;
}

function cancelPreview() {
  generationRequest?.abort();
  generationRequest = null;
  clearTimeout(previewTimer);
  renderRequest?.abort();
  renderRequest = null;
  stopAudio();
}

function invalidate(preview = true) {
  cancelPreview();
  latest = null;
  refreshButtons();
  status("Ready to render");
  if (preview && $("auto").checked && state.text.trim()) previewTimer = setTimeout(render, 350);
}

async function post(path, payload, signal) {
  const response = await fetch(path, {
    method: "POST", headers: {"Content-Type": "application/json"},
    body: JSON.stringify(payload), signal,
  });
  if (!response.ok) throw new Error((await response.json()).error);
  return response;
}

async function play(blob, message) {
  stopAudio();
  const url = URL.createObjectURL(blob);
  audioUrl = url;
  audio.src = url;
  try {
    await audio.play();
    if (url === audioUrl) status(message);
  } catch (error) {
    if (url === audioUrl) status(`${message} · Playback unavailable: ${error.message}`, true);
  }
}

async function render() {
  invalidate(false);
  const preset = snapshot();
  const request = new AbortController();
  renderRequest = request;
  status(`Rendering ${engines[preset.engine]}…`);
  try {
    const response = await post("/api/render", {...preset, includeDry: true}, request.signal);
    const audio = await response.blob();
    const wetBytes = Number(response.headers.get("X-Wet-Bytes"));
    const blob = wetBytes ? audio.slice(0, wetBytes, "audio/wav") : audio;
    const dry = wetBytes ? audio.slice(wetBytes, audio.size, "audio/wav") : null;
    if (request !== renderRequest) return;
    renderRequest = null;
    const milliseconds = Number(response.headers.get("X-Render-Ms"));
    const seconds = (blob.size - 44) / 32000;
    const label = [preset.name, engines[preset.engine], preset.mode === "rhythm" ? "Rhythm" : "Free",
      wetBytes ? preset.dsp.filter(stage => stage.enabled !== false && stage.effect !== "none")
        .map(stage => effects[stage.effect]).join(" → ") : null]
      .filter(Boolean).join(" · ");
    latest = {blob, dry, dryLabel: `${engines[preset.engine]} · Dry`, text: preset.text, label, name: preset.name || preset.engine};
    refreshButtons();
    await play(blob, `${label} · ${milliseconds.toFixed(1)} ms render · ${seconds.toFixed(2)} s audio`);
  } catch (error) {
    if (request === renderRequest) {
      renderRequest = null;
      status(error.message, true);
    }
  }
}

async function generatePhrase() {
  invalidate(false);
  const request = new AbortController();
  generationRequest = request;
  status("Generating phrase…");
  try {
    const payload = {...snapshot(), topic: Number($("phrase-topic").value)};
    const response = await post("/api/generate", payload, request.signal);
    const phrase = await response.json();
    if (generationRequest !== request) return;
    generationRequest = null;
    $("text").value = phrase;
    $("text").dispatchEvent(new Event("input"));
  } catch (error) {
    if (generationRequest !== request) return;
    generationRequest = null;
    status(error.message, true);
  }
}

function download(blob, filename, extension) {
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = `${filename.replace(/[^\p{L}\p{N}_. -]/gu, "_")}.${extension}`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function optionList(select, entries) {
  select.replaceChildren(...entries.map(([value, name]) => new Option(name, value)));
}

function selectOptions(key) {
  if (key !== "modifier") return choices[key];
  return schema.modifiers.flatMap((modifier, id) =>
    modifier[state.engine] && (state.mode !== "rhythm" || modifier.rhythm) ? [[id, modifier.label]] : []);
}

function isDisabled(key, values) {
  if (key === "carrier_pitch") return values.carrier === 2;
  if (state.mode === "rhythm" && ["speed", "duration_ms", "speedScale"].includes(key)) return true;
  if (key === "speed" && values.unit_duration_ms > 0) return true;
  if (key === "baseF0" && values.pitch_hz > 0) return true;
  if (key === "crossfade_ms" && values.crossfade === false) return true;
  if (["formantRandomCents", "bandwidthRandomPct"].includes(key) && values.enableFormantRandom === false) return true;
  if (/^nasalNotch/.test(key) && values.enableNasalNotch === false) return true;
  return /^stressPitchRise/.test(key) && values.enableStressPitch === false;
}

function makeControls(container, fields, values, update, prefix, sliderOnly = false) {
  container.replaceChildren();
  const groups = new Map();
  const elements = [];
  for (const field of fields) {
    const {key, group, min, max, step} = field;
    if (!groups.has(group)) {
      const fieldset = document.createElement("fieldset");
      const legend = document.createElement("legend");
      legend.textContent = group;
      fieldset.append(legend);
      container.append(fieldset);
      groups.set(group, fieldset);
    }
    const row = document.createElement("div");
    row.className = "field";
    const label = document.createElement("label");
    label.htmlFor = `${prefix}-${key}`;
    label.textContent = field.label || labels[key] || key;
    row.append(label);

    const options = field.options || selectOptions(key);
    const input = document.createElement(options ? "select" : "input");
    input.id = label.htmlFor;
    const inputs = [input];
    const change = value => {
      values[key] = value;
      update(key, value);
      for (const [otherKey, otherInputs] of elements)
        for (const other of otherInputs) other.disabled = isDisabled(otherKey, values);
    };
    if (options) {
      optionList(input, options);
      input.value = values[key];
      input.onchange = () => change(typeof field.default === "number" ? Number(input.value) : input.value);
      row.append(input);
    } else if (typeof field.default === "boolean") {
      input.type = "checkbox";
      input.checked = values[key];
      input.onchange = () => change(input.checked);
      row.append(input);
    } else {
      input.type = "range";
      Object.assign(input, {min, max, step, value: values[key]});
      if (sliderOnly) {
        const output = document.createElement("output");
        output.htmlFor = input.id;
        output.value = values[key];
        input.oninput = () => {
          output.value = input.value;
          change(Number(input.value));
        };
        row.append(input, output);
        input.disabled = isDisabled(key, values);
        elements.push([key, inputs]);
        groups.get(group).append(row);
        continue;
      }
      const number = document.createElement("input");
      number.type = "number";
      Object.assign(number, {min, max, step: field.integral ? step : "any", value: values[key]});
      number.setAttribute("aria-label", `${label.textContent} exact value`);
      inputs.push(number);
      input.oninput = () => {
        number.value = input.value;
        change(Number(input.value));
      };
      number.onchange = () => {
        if (!number.value || !number.validity.valid) {
          number.value = values[key];
          return;
        }
        input.value = number.value;
        change(Number(number.value));
      };
      row.append(input, number);
    }
    for (const element of inputs) element.disabled = isDisabled(key, values);
    elements.push([key, inputs]);
    groups.get(group).append(row);
  }
}

function selectedPhone() {
  return $("phone").value;
}

function drawPhones() {
  const index = selectedPhone();
  $("clear-phone").disabled = index === "" || !has(state.phones, index);
  if (index === "") {
    $("phone-fields").replaceChildren();
    return;
  }
  const values = {...state.controls, ...state.phones[index]};
  makeControls($("phone-fields"), schema.phone, values, (key, value) => {
    state.phones[index] ??= {};
    state.phones[index][key] = value;
    $("clear-phone").disabled = false;
    invalidate();
  }, "individual");
}

function forgetAnalysis() {
  phoneRequest?.abort();
  phoneRequest = null;
  optionList($("phone"), []);
  $("phone").disabled = true;
  $("phone-note").textContent = "Individual values override the corresponding phrase controls.";
  drawPhones();
}

async function analyze() {
  forgetAnalysis();
  const request = new AbortController();
  phoneRequest = request;
  try {
    const response = await post("/api/phones", snapshot(), request.signal);
    const renderedPhones = await response.json();
    if (phoneRequest !== request) return;
    optionList($("phone"), renderedPhones.map((phone, index) => [index, `${index + 1} · ${phone}`]));
    $("phone").disabled = !renderedPhones.length;
    $("phone-note").textContent = renderedPhones.length
      ? `${renderedPhones.length} phonemes. Individual values override the corresponding phrase controls.`
      : "No phonemes found.";
    drawPhones();
  } catch (error) {
    if (phoneRequest === request) status(error.message, true);
  }
}

function draw() {
  $("engine").value = state.engine;
  $("mode").value = state.mode;
  $("mode").disabled = !usesPhones(state.engine);
  $("text").value = state.text;
  $("engine-note").textContent = notes[state.engine];
  $("factory-label").hidden = state.engine !== "formant";
  $("factory").value = "";
  const compact = compactFormant();
  $("formant-mode").hidden = state.engine !== "formant";
  $("formant-view").value = formantView;
  $("randomize").hidden = !compact;
  $("phone-section").hidden = compact || !usesPhones(state.engine);
  $("control-note").textContent = usesPhones(state.engine)
    ? (state.mode === "rhythm"
      ? "The scheduler owns duration and rate. Explicit pitch overrides voice F0 for that phoneme."
      : "Explicit duration overrides speed and speedScale. Explicit pitch overrides the voice's base F0.")
    : state.engine === "espeak" ? ""
      : state.engine === "pico" ? "100% matches the firmware defaults."
      : "Speed changes unit limits and gaps. An explicit unit limit overrides speed. Unit resampling uses a nominal 110 Hz reference and can truncate or hold the recorded waveform.";
  if (compact) {
    $("control-note").textContent = "F4 on. Breathiness 0.047. Overlap, jitter and shimmer are zero. Other controls use defaults."
      + (state.mode === "rhythm" ? " The scheduler controls timing, so speedScale is inactive." : "");
  }
  const fields = engineFields(state.engine);
  const visible = compact
    ? compactKeys.map(key => ({...fields.find(field => field.key === key), group: "Voice"}))
    : fields;
  makeControls($("fields"), visible, state.controls, () => {
    drawPhones();
    invalidate();
  }, "control", compact);
  if (state.mode === "rhythm") {
    const rhythm = document.createElement("div");
    makeControls(rhythm, schema.rhythm, state.rhythm, () => invalidate(), "rhythm");
    $("fields").prepend(...rhythm.children);
  }
  drawPhones();
  drawDSP();
}

function drawDSP() {
  const chain = $("dsp-chain");
  chain.replaceChildren();
  state.dsp.forEach((stage, index) => {
    const row = $("dsp-stage").content.firstElementChild.cloneNode(true);
    const select = row.querySelector("select");
    const enabled = row.querySelector(".enable-dsp");
    const reset = row.querySelector(".reset-dsp");
    const remove = row.querySelector(".remove-dsp");
    const drawControls = () => {
      select.value = stage.effect;
      reset.disabled = stage.effect === "none";
      enabled.checked = stage.enabled !== false;
      enabled.setAttribute("aria-label", `Enable ${effects[stage.effect]}`);
      remove.setAttribute("aria-label", `Remove ${effects[stage.effect]}`);
      makeControls(row.querySelector(".groups"), schema.dsp[stage.effect],
        stage.controls, () => invalidate(), `dsp-${index}`);
    };
    enabled.onchange = () => {
      stage.enabled = enabled.checked;
      invalidate();
    };
    select.onchange = () => {
      stage.effect = select.value;
      stage.controls = defaults(schema.dsp[stage.effect]);
      drawControls();
      invalidate();
    };
    reset.onclick = () => {
      stage.controls = defaults(schema.dsp[stage.effect]);
      drawControls();
      invalidate();
    };
    remove.onclick = () => {
      if (!window.confirm(`Remove ${effects[stage.effect]} from the DSP chain?`)) return;
      state.dsp.splice(index, 1);
      drawDSP();
      (chain.children[index]?.querySelector("select") || $("add-dsp")).focus();
      invalidate();
    };
    drawControls();
    chain.append(row);
  });
}

function defaultEngineControls(engine) {
  const values = defaults(engineFields(engine));
  if (engine === "formant" && formantView === "compact") values.pitch_hz = 120;
  return values;
}

function newState(engine, text, dsp = []) {
  return {
    version: 1, engine, text, mode: "free", controls: defaultEngineControls(engine),
    rhythm: defaults(schema.rhythm), phones: {}, dsp,
  };
}

function checkValues(values, fields, complete, engine, mode) {
  if (!values || typeof values !== "object" || Array.isArray(values)) throw new Error("Invalid preset controls.");
  const byKey = new Map(fields.map(field => [field.key, field]));
  if (complete && Object.keys(values).length !== fields.length) throw new Error("Incomplete preset controls.");
  for (const [key, value] of Object.entries(values)) {
    const field = byKey.get(key);
    const options = key === "modifier"
      ? schema.modifiers.flatMap((modifier, id) =>
        modifier[engine] && (mode !== "rhythm" || modifier.rhythm) ? [[id]] : [])
      : field?.options || choices[key];
    if (!field || typeof value !== typeof field.default ||
        (typeof value === "number" && (!Number.isFinite(value) || value < field.min || value > field.max ||
        (field.integral && (!Number.isInteger(value) || (value - field.min) % field.step !== 0)))) ||
        (options && !options.some(([choice]) => choice === value))) {
      throw new Error(`Invalid preset control: ${key}`);
    }
  }
}

function loadPreset(preset) {
  if (preset?.engine === "diphone-original") preset = {...preset, engine: "diphone"};
  if (!preset || preset.version !== 1 || !has(engines, preset.engine) ||
      !["free", "rhythm"].includes(preset.mode) ||
      (preset.mode === "rhythm" && !usesPhones(preset.engine)) ||
      typeof preset.text !== "string" || preset.text.length > 511 || preset.text.includes("\0") ||
      typeof preset.name !== "string" || preset.name.length > 80) throw new Error("Invalid version 1 preset.");
  checkValues(preset.controls, engineFields(preset.engine), true, preset.engine, preset.mode);
  checkValues(preset.rhythm, schema.rhythm, true, preset.engine, preset.mode);
  if (!preset.phones || typeof preset.phones !== "object" || Array.isArray(preset.phones) ||
      Object.keys(preset.phones).length > 256 ||
      (!usesPhones(preset.engine) && Object.keys(preset.phones).length)) throw new Error("Invalid phoneme overrides.");
  for (const [index, values] of Object.entries(preset.phones)) {
    if (!/^(0|[1-9][0-9]{0,2})$/.test(index)) throw new Error("Invalid phoneme index.");
    checkValues(values, schema.phone, false, preset.engine, preset.mode);
  }
  const dsp = !has(preset, "dsp") ? [] : Array.isArray(preset.dsp) ? preset.dsp : [preset.dsp];
  for (const stage of dsp) {
    if (!stage || typeof stage.effect !== "string" || !has(effects, stage.effect) ||
        (has(stage, "enabled") && typeof stage.enabled !== "boolean"))
      throw new Error("Invalid preset DSP effect.");
    checkValues(stage.controls, schema.dsp[stage.effect], true, preset.engine, preset.mode);
  }
  state = structuredClone({...preset, dsp});
  if (state.engine === "formant") {
    const compact = compactControls(state.controls);
    const matches = Object.entries(compact).every(([key, value]) => state.controls[key] === value);
    formantView = matches && !Object.keys(state.phones).length ? "compact" : "advanced";
  }
  $("name").value = preset.name;
  forgetAnalysis();
  draw();
  invalidate();
}

function savedPresets() {
  return JSON.parse(localStorage.getItem(storageKey) || "[]");
}

function refreshSaved(selected = "") {
  optionList($("saved"), [["", "Choose preset"], ...savedPresets().map(item => [item.name, item.name])]);
  $("saved").value = selected;
}

function report(action) {
  return async () => {
    try { await action(); }
    catch (error) { status(error.message, true); }
  };
}

async function start() {
  const response = await fetch("/api/schema");
  if (!response.ok) throw new Error("Could not load native controls.");
  schema = await response.json();
  state = newState("formant", $("text").value);
  applyCompact();
  const candidateOptions = Object.keys(schema.panelPresets).map(name => new Option(name, name));
  const upstreamOptions = Object.keys(schema.presets).map(name => new Option(name, name));
  const candidates = document.createElement("optgroup");
  candidates.label = "Panel candidates · dark to bright";
  candidates.append(...candidateOptions);
  const upstream = document.createElement("optgroup");
  upstream.label = "TinyTTSTools voices";
  upstream.append(...upstreamOptions);
  $("factory").replaceChildren(new Option("Choose voice", ""), candidates, upstream);
  refreshSaved();
  draw();
  refreshButtons();
  status("Ready to render");

  $("engine").onchange = () => {
    const engine = $("engine").value;
    if ([state.engine, engine].every(value => value === "diphone" || value === "diphone-v1")) {
      state.engine = engine;
      draw();
      invalidate();
      return;
    }
    state = newState(engine, state.text, state.dsp);
    if (compactFormant()) applyCompact();
    $("name").value = "";
    forgetAnalysis();
    draw();
    invalidate();
  };
  $("formant-view").onchange = () => {
    formantView = $("formant-view").value;
    if (compactFormant()) applyCompact();
    draw();
    invalidate();
  };
  $("randomize").onclick = randomizeVoice;
  $("mode").onchange = () => {
    state.mode = $("mode").value;
    if (state.mode === "rhythm" && !schema.modifiers[state.controls.modifier].rhythm) {
      state.controls.modifier = 0;
    }
    state.phones = {};
    forgetAnalysis();
    draw();
    invalidate();
  };
  $("text").oninput = () => {
    state.text = $("text").value;
    state.phones = {};
    forgetAnalysis();
    invalidate();
  };
  $("auto").onchange = () => { if (!$("auto").checked) clearTimeout(previewTimer); };
  $("generate").onclick = generatePhrase;
  $("render").onclick = render;
  $("play").onclick = () => {
    cancelPreview();
    play(latest.blob, latest.label);
  };
  $("play-dry").onclick = () => {
    cancelPreview();
    play(latest.dry, latest.dryLabel);
  };
  $("add-dsp").onclick = () => {
    state.dsp.push({effect: "none", controls: {}, enabled: true});
    drawDSP();
    $("dsp-chain").lastElementChild.querySelector("select").focus();
    invalidate();
  };
  $("stop").onclick = () => { cancelPreview(); status("Stopped"); };
  $("wav").onclick = () => download(latest.blob, latest.name, "wav");
  for (const slot of ["a", "b"]) {
    $(`capture-${slot}`).onclick = () => { slots[slot] = latest; refreshButtons(); };
    $(`play-${slot}`).onclick = () => {
      cancelPreview();
      play(slots[slot].blob, `${slot.toUpperCase()} · ${slots[slot].label}`);
    };
  }
  $("factory").onchange = () => {
    const name = $("factory").value;
    if (!name) return;
    if (has(schema.panelPresets, name)) {
      Object.assign(state.controls, schema.panelPresets[name], {modifier: 0});
      formantView = "compact";
      applyCompact();
    } else {
      const voice = schema.presets[name];
      Object.assign(state.controls, voice);
      if (compactFormant()) {
        state.controls.pitch_hz = voice.baseF0;
        applyCompact();
      }
    }
    $("name").value = name;
    draw();
    invalidate();
  };
  $("reset").onclick = () => {
    state.controls = defaultEngineControls(state.engine);
    if (compactFormant()) applyCompact();
    state.rhythm = defaults(schema.rhythm);
    state.phones = {};
    $("name").value = "";
    draw();
    invalidate();
  };
  $("save").onclick = report(() => {
    const preset = snapshot();
    if (!preset.name) throw new Error("Name the preset before saving.");
    const saved = savedPresets().filter(item => item.name !== preset.name);
    saved.push(preset);
    localStorage.setItem(storageKey, JSON.stringify(saved));
    refreshSaved(preset.name);
    status(`Saved ${preset.name}`);
  });
  $("load").onclick = report(() => {
    const preset = savedPresets().find(item => item.name === $("saved").value);
    if (preset) loadPreset(preset);
  });
  $("export").onclick = () => {
    const preset = snapshot();
    download(new Blob([JSON.stringify(preset, null, 2) + "\n"], {type: "application/json"}),
             preset.name || preset.engine, "json");
  };
  $("import").onclick = () => $("file").click();
  $("file").onchange = report(async () => {
    const file = $("file").files[0];
    $("file").value = "";
    if (!file) return;
    if (file.size > 64 * 1024) throw new Error("Preset must be at most 64 KiB.");
    loadPreset(JSON.parse(await file.text()));
  });
  $("analyze").onclick = analyze;
  $("phone").onchange = drawPhones;
  $("clear-phone").onclick = () => { delete state.phones[selectedPhone()]; drawPhones(); invalidate(); };
}

start().catch(error => status(error.message, true));
