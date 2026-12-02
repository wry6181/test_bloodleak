'use strict';

const MAX_TERMINAL_LINES = 400;
const MAX_CHART_POINTS = 180;

const els = {
  connectBtn: document.getElementById('connectBtn'),
  disconnectBtn: document.getElementById('disconnectBtn'),
  connDot: document.getElementById('connDot'),
  connText: document.getElementById('connText'),
  unsupported: document.getElementById('unsupported'),
  startBtn: document.getElementById('startBtn'),
  stopBtn: document.getElementById('stopBtn'),
  mainBtn: document.getElementById('mainBtn'),
  mediumButtons: Array.from(document.querySelectorAll('[data-medium]')),
  simLedButtons: Array.from(document.querySelectorAll('[data-simled]')),
  gp16Mode: document.getElementById('gp16Mode'),
  dacSource: document.getElementById('dacSource'),
  gp15Mode: document.getElementById('gp15Mode'),
  gp15Freq: document.getElementById('gp15Freq'),
  gp15Duty: document.getElementById('gp15Duty'),
  applyModeBtn: document.getElementById('applyModeBtn'),
  applyPwmBtn: document.getElementById('applyPwmBtn'),
  supRed: document.getElementById('supRed'),
  supGreen: document.getElementById('supGreen'),
  conRed: document.getElementById('conRed'),
  conGreen: document.getElementById('conGreen'),
  supEnable: document.getElementById('supEnable'),
  conEnable: document.getElementById('conEnable'),
  applyOverrideBtn: document.getElementById('applyOverrideBtn'),
  disableOverrideBtn: document.getElementById('disableOverrideBtn'),
  terminal: document.getElementById('terminal'),
  autoscroll: document.getElementById('autoscroll'),
  clearLogBtn: document.getElementById('clearLogBtn'),
  stMedium: document.getElementById('stMedium'),
  stPwm: document.getElementById('stPwm'),
  stPwmOut: document.getElementById('stPwmOut'),
  stIn: document.getElementById('stIn'),
  stOut: document.getElementById('stOut'),
  stSup: document.getElementById('stSup'),
  stSupDuty: document.getElementById('stSupDuty'),
  stCon: document.getElementById('stCon'),
  stConDuty: document.getElementById('stConDuty'),
  simState: document.getElementById('simState'),
  lastUpdate: document.getElementById('lastUpdate'),
  chart: document.getElementById('chart'),
};

const STATUS_RE = /^MED:(\w+)\s*\|\s*PWM:\s*([\d.]+)%\s*@\s*([\d.]+)Hz\s*\|\s*PWMOUT:\s*([\d.]+)%\s*@\s*([\d.]+)Hz\s*\|\s*IN:(RED|GREEN)\s*\|\s*OUT:(RED|GREEN)\s*\|\s*SUP:([\d.]+)V\(\s*([\d.]+)%\)\s*\|\s*CON:([\d.]+)V\(\s*([\d.]+)%\)/;
const SIM_RENDER_RE = /^GP16:\s*(.+?)\s*\|\s*DAC source:\s*(.+?)(?:\s*\(menu 10\))?$/;
const GP16_LINE_RE = /^GP16:\s*(PASS \(GP17\)|RED \(fixed\)|GREEN \(fixed\)|SIM \(GP18\))$/;
const SOURCE_LINE_RE = /^DAC source:\s*(SIM \(GP18\)|INPUT \(GP17\)|OUTPUT \(GP16\))$/;
const SUP_OVERRIDE_RE = /^SUP:\s*RED\s*([\d.]+)V\s*GREEN\s*([\d.]+)V\s*\[(ON|OFF)\]/;
const CON_OVERRIDE_RE = /^CON:\s*RED\s*([\d.]+)V\s*GREEN\s*([\d.]+)V\s*\[(ON|OFF)\]/;
const SIM_LED_MSG_RE = /^Sim LED:\s*(RED \(fixed\)|GREEN \(fixed\)|AUTO \(1 Hz\))$/;
const GP15_LINE_RE = /^GP15:\s*(ECHO \(GP14\)|CUSTOM)(?:\s*\(fixed:\s*([\d.]+)\s*Hz\s*\/\s*([\d.]+)\s*%\))?/;

let port = null;
let reader = null;
let writer = null;
let readLoopPromise = null;
let connected = false;
let manualDisconnect = false;
let simRunning = false;
let busy = false;
let textBuffer = '';
let writeChain = Promise.resolve();

const terminalLines = [];
const chartPoints = [];

function delay(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function appendTerminal(line) {
  if (line === '' && terminalLines[terminalLines.length - 1] === '') return;
  terminalLines.push(line);
  if (terminalLines.length > MAX_TERMINAL_LINES) {
    terminalLines.splice(0, terminalLines.length - MAX_TERMINAL_LINES);
  }
  els.terminal.textContent = terminalLines.join('\n');
  if (els.autoscroll.checked) {
    els.terminal.scrollTop = els.terminal.scrollHeight;
  }
}

function setLed(el, value) {
  el.textContent = value;
  el.classList.toggle('red', value === 'RED');
  el.classList.toggle('green', value === 'GREEN');
}

function setActiveButton(buttons, attribute, wanted) {
  for (const button of buttons) {
    button.classList.toggle('active', button.dataset[attribute] === wanted);
  }
}

function setGp16ModeByName(name) {
  const value = {
    'PASS (GP17)': '1',
    'RED (fixed)': '2',
    'GREEN (fixed)': '3',
    'SIM (GP18)': '4',
  }[name.trim()];
  if (value) els.gp16Mode.value = value;
}

function setDacSourceByName(name) {
  const value = {
    'SIM (GP18)': '5',
    'INPUT (GP17)': '6',
    'OUTPUT (GP16)': '7',
  }[name.trim()];
  if (value) els.dacSource.value = value;
}

function setActiveMedium(medium) {
  const key = { WATER: 'w', BLOOD: 'b', AIR: 'a' }[medium];
  if (key) setActiveButton(els.mediumButtons, 'medium', key);
}

function setActiveSimLed(name) {
  const key = {
    'AUTO (1 Hz)': 't',
    'RED (fixed)': 'r',
    'GREEN (fixed)': 'g',
  }[name.trim()];
  if (key) setActiveButton(els.simLedButtons, 'simled', key);
}

function updateStatus(match) {
  const [, medium, pwmDuty, pwmHz, pwmOutDuty, pwmOutHz, inputLed, outputLed, supV, supDuty, conV, conDuty] = match;
  els.stMedium.textContent = medium;
  els.stPwm.textContent = `${Number(pwmDuty).toFixed(1)} % · ${Math.round(Number(pwmHz))} Hz`;
  els.stPwmOut.textContent = `${Number(pwmOutDuty).toFixed(1)} % · ${Math.round(Number(pwmOutHz))} Hz`;
  setLed(els.stIn, inputLed);
  setLed(els.stOut, outputLed);
  els.stSup.textContent = `${Number(supV).toFixed(2)} V`;
  els.stSupDuty.textContent = `${Number(supDuty).toFixed(1)} %`;
  els.stCon.textContent = `${Number(conV).toFixed(2)} V`;
  els.stConDuty.textContent = `${Number(conDuty).toFixed(1)} %`;
  els.lastUpdate.textContent = `Utolsó frissítés: ${new Date().toLocaleTimeString()}`;
  setActiveMedium(medium);
  if (!simRunning) setSimRunning(true);
  addChartPoint(Number(supV), Number(conV));
}

function processLine(line) {
  const trimmed = line.trim();
  if (!trimmed) {
    appendTerminal('');
    return;
  }

  const status = trimmed.match(STATUS_RE);
  if (status) {
    updateStatus(status);
    return;
  }

  if (/simulation running/i.test(trimmed)) setSimRunning(true);
  if (/simulation stopped/i.test(trimmed)) setSimRunning(false);

  const simRender = trimmed.match(SIM_RENDER_RE);
  if (simRender) {
    setGp16ModeByName(simRender[1]);
    setDacSourceByName(simRender[2]);
  }

  const gp16Line = trimmed.match(GP16_LINE_RE);
  if (gp16Line) setGp16ModeByName(gp16Line[1]);

  const sourceLine = trimmed.match(SOURCE_LINE_RE);
  if (sourceLine) setDacSourceByName(sourceLine[1]);

  const supOverride = trimmed.match(SUP_OVERRIDE_RE);
  if (supOverride && !busy) {
    els.supRed.value = Number(supOverride[1]).toFixed(2);
    els.supGreen.value = Number(supOverride[2]).toFixed(2);
    els.supEnable.checked = supOverride[3] === 'ON';
  }

  const conOverride = trimmed.match(CON_OVERRIDE_RE);
  if (conOverride && !busy) {
    els.conRed.value = Number(conOverride[1]).toFixed(2);
    els.conGreen.value = Number(conOverride[2]).toFixed(2);
    els.conEnable.checked = conOverride[3] === 'ON';
  }

  const simLedMsg = trimmed.match(SIM_LED_MSG_RE);
  if (simLedMsg) setActiveSimLed(simLedMsg[1]);

  const gp15Line = trimmed.match(GP15_LINE_RE);
  if (gp15Line && !busy) {
    els.gp15Mode.value = gp15Line[1].startsWith('ECHO') ? '8' : '9';
    if (gp15Line[2] !== undefined) {
      els.gp15Freq.value = String(Math.round(Number(gp15Line[2])));
    }
    if (gp15Line[3] !== undefined) {
      els.gp15Duty.value = Number(gp15Line[3]).toFixed(1);
    }
    updateGp15Fields();
  }

  appendTerminal(line);
}

function handleChunk(chunk) {
  textBuffer += chunk;

  while (true) {
    const index = textBuffer.search(/[\r\n]/);
    if (index < 0) break;

    const separator = textBuffer[index];
    const line = textBuffer.slice(0, index);
    let rest = textBuffer.slice(index + 1);
    if (separator === '\r' && rest.startsWith('\n')) {
      rest = rest.slice(1);
    }
    textBuffer = rest;
    processLine(line);
  }

  if (textBuffer.length > 4096) {
    processLine(textBuffer);
    textBuffer = '';
  }
}

function addChartPoint(sup, con) {
  chartPoints.push({ sup, con });
  if (chartPoints.length > MAX_CHART_POINTS) chartPoints.shift();
  drawChart();
}

function drawChart() {
  const canvas = els.chart;
  const ctx = canvas.getContext('2d');
  const width = canvas.width;
  const height = canvas.height;

  ctx.clearRect(0, 0, width, height);
  ctx.fillStyle = '#0b1117';
  ctx.fillRect(0, 0, width, height);

  ctx.strokeStyle = '#26313c';
  ctx.lineWidth = 1;
  for (let i = 0; i <= 4; i++) {
    const y = 12 + (height - 28) * i / 4;
    ctx.beginPath();
    ctx.moveTo(10, y);
    ctx.lineTo(width - 10, y);
    ctx.stroke();
  }

  ctx.fillStyle = '#8b98a5';
  ctx.font = '12px ui-monospace, monospace';
  ctx.fillText('3.3 V', 12, 18);
  ctx.fillText('0 V', 12, height - 10);

  if (chartPoints.length < 2) return;

  const start = MAX_CHART_POINTS - chartPoints.length;
  const xFor = (index) => 10 + (width - 20) * (start + index) / (MAX_CHART_POINTS - 1);
  const yFor = (voltage) => 12 + (height - 28) * (1 - Math.min(3.3, Math.max(0, voltage)) / 3.3);

  function drawLine(key, color) {
    ctx.strokeStyle = color;
    ctx.lineWidth = 2;
    ctx.beginPath();
    chartPoints.forEach((point, index) => {
      const x = xFor(index);
      const y = yFor(point[key]);
      if (index === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });
    ctx.stroke();
  }

  drawLine('sup', '#39c5cf');
  drawLine('con', '#f0883e');
}

function setSimRunning(running) {
  if (simRunning === running) return;
  simRunning = running;
  els.simState.textContent = `Szimuláció: ${running ? 'fut' : 'áll'}`;
  updateControls();
}

function updateControls() {
  const live = connected && simRunning && !busy;
  els.connectBtn.disabled = connected || busy;
  els.disconnectBtn.disabled = !connected || busy;
  els.startBtn.disabled = busy || !connected || simRunning;
  els.stopBtn.disabled = busy || !connected || !simRunning;
  els.mainBtn.disabled = busy || !connected;
  for (const button of els.mediumButtons) button.disabled = !live;
  for (const button of els.simLedButtons) button.disabled = !live;
  els.applyModeBtn.disabled = busy || !connected;
  els.applyPwmBtn.disabled = busy || !connected;
  els.applyOverrideBtn.disabled = busy || !connected || !simRunning;
  els.disableOverrideBtn.disabled = busy || !connected || !simRunning;
}

function updateConnectionUI() {
  els.connDot.classList.toggle('online', connected);
  els.connDot.classList.toggle('offline', !connected);
  els.connText.textContent = connected ? 'Csatlakozva' : 'Nincs kapcsolat';
  updateControls();
}

function queueWrite(data) {
  if (!writer) return Promise.resolve();
  writeChain = writeChain.then(async () => {
    try {
      await writer.write(new TextEncoder().encode(data));
    } catch (error) {
      appendTerminal(`Írási hiba: ${error.message}`);
    }
  });
  return writeChain;
}

function send(data) {
  return queueWrite(data);
}

function sendLine(line) {
  return queueWrite(`${line}\n`);
}

async function connect() {
  if (!('serial' in navigator)) {
    els.unsupported.classList.remove('hidden');
    return;
  }

  try {
    port = await navigator.serial.requestPort();
    await port.open({ baudRate: 115200 });
    writer = port.writable.getWriter();
    connected = true;
    manualDisconnect = false;
    simRunning = false;
    els.simState.textContent = 'Szimuláció: áll';
    updateConnectionUI();
    appendTerminal('--- Csatlakozva ---');
    readLoopPromise = readLoop();
  } catch (error) {
    appendTerminal(`Kapcsolódási hiba: ${error.message}`);
  }
}

async function readLoop() {
  const decoder = new TextDecoder();
  try {
    reader = port.readable.getReader();
    while (!manualDisconnect) {
      const { value, done } = await reader.read();
      if (done) break;
      if (value) handleChunk(decoder.decode(value, { stream: true }));
    }
  } catch (error) {
    if (!manualDisconnect) {
      appendTerminal(`Olvasási hiba: ${error.message}`);
    }
  } finally {
    try {
      reader.releaseLock();
    } catch (_) {
      // ignore
    }
    reader = null;

    if (!manualDisconnect) {
      connected = false;
      simRunning = false;
      els.simState.textContent = 'Szimuláció: áll';
      updateConnectionUI();
      appendTerminal('--- A kapcsolat megszakadt ---');
      try {
        writer.releaseLock();
      } catch (_) {
        // ignore
      }
      writer = null;
      try {
        await port.close();
      } catch (_) {
        // ignore
      }
      port = null;
    }
  }
}

async function disconnect() {
  manualDisconnect = true;
  connected = false;
  simRunning = false;
  els.simState.textContent = 'Szimuláció: áll';
  updateConnectionUI();

  if (reader) {
    try {
      await reader.cancel();
    } catch (_) {
      // ignore
    }
  }
  if (readLoopPromise) {
    try {
      await readLoopPromise;
    } catch (_) {
      // ignore
    }
    readLoopPromise = null;
  }
  if (writer) {
    try {
      writer.releaseLock();
    } catch (_) {
      // ignore
    }
    writer = null;
  }
  if (port) {
    try {
      await port.close();
    } catch (_) {
      // ignore
    }
    port = null;
  }

  appendTerminal('--- Kapcsolat bontva ---');
}

async function runSequence(sequence) {
  if (busy) return;
  busy = true;
  updateControls();
  try {
    await sequence();
  } catch (error) {
    appendTerminal(`Parancs hiba: ${error.message}`);
  } finally {
    busy = false;
    updateControls();
  }
}

async function startSimulation() {
  await send('0');
  await delay(350);
  await sendLine('0');
  await delay(120);
  await sendLine('0');
  await delay(120);
  await sendLine('3');
  await delay(250);
  await sendLine('');
}

async function stopSimulation() {
  await send('0');
  await delay(350);
  await sendLine('0');
  await delay(120);
  await sendLine('0');
  await delay(120);
  setSimRunning(false);
}

async function goMain() {
  await send('0');
  await delay(350);
  await sendLine('0');
  await delay(120);
  await sendLine('0');
  await delay(120);
  setSimRunning(false);
}

async function applyMode() {
  const wasRunning = simRunning;
  const gp16 = els.gp16Mode.value;
  const source = els.dacSource.value;

  if (wasRunning) {
    await send('0');
    await delay(350);
  }

  await sendLine('0');
  await delay(120);
  await sendLine('0');
  await delay(120);
  await sendLine('10');
  await delay(250);
  await sendLine(gp16);
  await delay(150);
  await sendLine(source);
  await delay(150);
  await sendLine('0');
  await delay(150);

  if (wasRunning) {
    await sendLine('3');
    await delay(250);
    await sendLine('');
  }
}

async function applyPwmOut() {
  const wasRunning = simRunning;
  const mode = els.gp15Mode.value;
  const freq = clampFrequency(els.gp15Freq.value);
  const duty = clampDuty(els.gp15Duty.value);

  if (wasRunning) {
    await send('0');
    await delay(350);
  }

  await sendLine('0');
  await delay(120);
  await sendLine('0');
  await delay(120);
  await sendLine('10');
  await delay(250);
  await sendLine(mode);
  await delay(150);
  if (mode === '9') {
    await sendLine('10');
    await delay(150);
    await sendLine(String(freq));
    await delay(150);
    await sendLine('11');
    await delay(150);
    await sendLine(duty.toFixed(1));
    await delay(150);
  }
  await sendLine('0');
  await delay(150);

  if (wasRunning) {
    await sendLine('3');
    await delay(250);
    await sendLine('');
  }
}

function clampVoltage(value) {
  const number = Number(value);
  if (!Number.isFinite(number)) return 0;
  return Math.min(3.3, Math.max(0, number));
}

function clampFrequency(value) {
  const number = Math.round(Number(value));
  if (!Number.isFinite(number)) return 10000;
  return Math.min(125000000, Math.max(1, number));
}

function clampDuty(value) {
  const number = Number(value);
  if (!Number.isFinite(number)) return 0;
  return Math.min(100, Math.max(0, number));
}

async function applyOverride() {
  if (!simRunning) return;

  // Capture the user's choice at the start; the firmware's menu renders
  // update the checkboxes during the sequence.
  const supEnabled = els.supEnable.checked;
  const conEnabled = els.conEnable.checked;
  const supRed = clampVoltage(els.supRed.value);
  const supGreen = clampVoltage(els.supGreen.value);
  const conRed = clampVoltage(els.conRed.value);
  const conGreen = clampVoltage(els.conGreen.value);

  const enabledValues = [];
  if (supEnabled) {
    enabledValues.push(
      { choice: '1', value: supRed },
      { choice: '2', value: supGreen },
    );
  }
  if (conEnabled) {
    enabledValues.push(
      { choice: '3', value: conRed },
      { choice: '4', value: conGreen },
    );
  }

  const supText = supEnabled
    ? `ON (RED ${supRed.toFixed(2)}, GREEN ${supGreen.toFixed(2)})`
    : 'OFF';
  const conText = conEnabled
    ? `ON (RED ${conRed.toFixed(2)}, GREEN ${conGreen.toFixed(2)})`
    : 'OFF';
  appendTerminal(`Override -> SUP: ${supText} | CON: ${conText}`);

  await send('v');
  await delay(250);
  // Turn both overrides off, then only set the enabled one(s): setting a
  // value automatically enables that output's override. The unchecked
  // output is left untouched and stays off.
  await sendLine('7');
  await delay(120);

  for (const item of enabledValues) {
    await sendLine(item.choice);
    await delay(100);
    await sendLine(item.value.toFixed(2));
    await delay(120);
  }

  await sendLine('0');
  await delay(150);
}

async function disableOverride() {
  if (!simRunning) return;
  await send('v');
  await delay(250);
  await sendLine('7');
  await delay(120);
  await sendLine('0');
  await delay(150);
}

function updateGp15Fields() {
  const custom = els.gp15Mode.value === '9';
  els.gp15Freq.disabled = !custom;
  els.gp15Duty.disabled = !custom;
}

els.connectBtn.addEventListener('click', () => runSequence(connect));
els.disconnectBtn.addEventListener('click', () => runSequence(disconnect));
els.startBtn.addEventListener('click', () => runSequence(startSimulation));
els.stopBtn.addEventListener('click', () => runSequence(stopSimulation));
els.mainBtn.addEventListener('click', () => runSequence(goMain));
els.applyModeBtn.addEventListener('click', () => runSequence(applyMode));
els.applyPwmBtn.addEventListener('click', () => runSequence(applyPwmOut));
els.gp15Mode.addEventListener('change', updateGp15Fields);
els.applyOverrideBtn.addEventListener('click', () => runSequence(applyOverride));
els.disableOverrideBtn.addEventListener('click', () => runSequence(disableOverride));

for (const button of els.mediumButtons) {
  button.addEventListener('click', () => {
    setActiveButton(els.mediumButtons, 'medium', button.dataset.medium);
    send(button.dataset.medium);
  });
}

for (const button of els.simLedButtons) {
  button.addEventListener('click', () => {
    setActiveButton(els.simLedButtons, 'simled', button.dataset.simled);
    send(button.dataset.simled);
  });
}

els.clearLogBtn.addEventListener('click', () => {
  terminalLines.length = 0;
  els.terminal.textContent = '';
});

updateGp15Fields();

if (!('serial' in navigator)) {
  els.unsupported.classList.remove('hidden');
  els.connectBtn.disabled = true;
} else {
  updateConnectionUI();
}

drawChart();
