// Grove dashboard: live values over Socket.IO, history over the REST API.
const SENSORS = [
  { id: 'temperature', label: 'Temperature', unit: '°C', digits: 1 },
  { id: 'humidity', label: 'Humidity', unit: '%', digits: 0 },
  { id: 'pressure', label: 'Pressure', unit: 'hPa', digits: 1 },
  { id: 'light', label: 'Light', unit: '%', digits: 0 },
  { id: 'sound', label: 'Sound level', unit: '', digits: 0 },
];
const WINDOW_MS = 15 * 60 * 1000;
const series = Object.fromEntries(SENSORS.map(s => [s.id, []]));

const cards = document.getElementById('cards');
for (const s of SENSORS) {
  cards.insertAdjacentHTML('beforeend', `
    <article class="card missing" id="card-${s.id}">
      <h2>${s.label}</h2>
      <p class="value">no data yet</p>
      <svg viewBox="0 0 100 40" preserveAspectRatio="none"><polyline points=""/></svg>
      <p class="range"></p>
    </article>`);
}

function render(id) {
  const s = SENSORS.find(x => x.id === id);
  const points = series[id];
  const card = document.getElementById(`card-${id}`);
  if (!points.length) return;
  const last = points[points.length - 1].value;
  card.classList.remove('missing');
  card.querySelector('.value').innerHTML = `${last.toFixed(s.digits)} <small>${s.unit}</small>`;
  const now = Date.now();
  const values = points.map(p => p.value);
  const min = Math.min(...values), max = Math.max(...values);
  const span = max - min || 1;
  const line = points.map(p => {
    const x = 100 - ((now - p.ts) / WINDOW_MS) * 100;
    const y = 38 - ((p.value - min) / span) * 36;
    return `${x.toFixed(2)},${y.toFixed(2)}`;
  }).join(' ');
  card.querySelector('polyline').setAttribute('points', line);
  card.querySelector('.range').textContent = `min ${min.toFixed(s.digits)} · max ${max.toFixed(s.digits)} ${s.unit}`;
}

function add(id, ts, value) {
  const list = series[id];
  list.push({ ts, value });
  while (list.length && Date.now() - list[0].ts > WINDOW_MS) list.shift();
}

async function loadHistory() {
  for (const s of SENSORS) {
    const response = await fetch(`/history/${s.id}/15`);
    if (!response.ok) continue;
    for (const row of await response.json()) add(s.id, Date.parse(row.ts), row.value);
    render(s.id);
  }
}

const socket = io(`http://${window.location.host}`);
const status = document.getElementById('status');
socket.on('connect', () => { status.textContent = 'live'; status.className = 'live'; });
socket.on('disconnect', () => { status.textContent = 'disconnected'; status.className = ''; });
socket.on('samples', message => {
  for (const s of SENSORS) {
    if (typeof message[s.id] === 'number') {
      add(s.id, message.ts, message[s.id]);
      render(s.id);
    }
  }
});

// The LED round trip: page -> Linux -> Bridge.call -> sketch -> back to the page.
const button = document.getElementById('led');
const ledTime = document.getElementById('led-time');
let sentAt = 0;
button.addEventListener('click', () => {
  sentAt = performance.now();
  socket.emit('led', { on: button.getAttribute('aria-pressed') !== 'true' });
});
socket.on('led_response', ({ on, call_ms }) => {
  button.setAttribute('aria-pressed', String(on));
  button.textContent = on ? 'Turn the LED off' : 'Turn the LED on';
  ledTime.textContent = `round trip ${Math.round(performance.now() - sentAt)} ms, of which Bridge.call ${call_ms} ms`;
});

loadHistory();
