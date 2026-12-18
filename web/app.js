'use strict';
const byId = id => document.getElementById(id);
const text = (id, value) => {
  const node = byId(id);
  if (node.textContent !== String(value)) node.textContent = value;
};
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
const kib = n => (n / 1024).toLocaleString('fr-FR', {maximumFractionDigits: 1}) + ' Kio';
const state = {phase: '', storage: false, scanning: false, sending: false, saved: false, samples: []};

async function request(path, method = 'GET', data) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 6500);
  try {
    const headers = {'X-ESP32-Portal': '1'};
    if (data) headers['Content-Type'] = 'application/json';
    const response = await fetch('/api/' + path, {
      method, headers, body: data ? JSON.stringify(data) : undefined,
      cache: 'no-store', signal: controller.signal
    });
    if (!response.ok) throw new Error(String(response.status));
    return {code: response.status, data: await response.json()};
  } finally { clearTimeout(timer); }
}

function controls() {
  const locked = !state.storage || state.sending || ['testing','joining','saved'].includes(state.phase);
  byId('fields').disabled = locked;
  byId('submit').disabled = locked || state.scanning;
  byId('scan').disabled = locked || state.scanning;
  byId('networks').querySelectorAll('button').forEach(button => { button.disabled = locked; });
}

function feedback(message, warning = false) {
  const box = byId('feedback');
  box.hidden = !message;
  box.classList.toggle('warn', warning);
  if (box.textContent !== message) box.textContent = message;
}

function passwordMode() {
  const open = byId('open').checked;
  byId('password').disabled = byId('show').disabled = open;
  byId('password').required = !open;
  if (open) byId('password').value = '';
}

function highlight() {
  for (const button of byId('networks').children) {
    button.setAttribute('aria-pressed', String(button.dataset.ssid === byId('ssid').value));
  }
}

function displayNetworks(networks) {
  const list = byId('networks');
  list.replaceChildren();
  text('scanText', networks.length ? 'Sélectionne un réseau pour remplir le formulaire.' : 'Aucun réseau détecté. Réessaie ou saisis le SSID.');
  for (const network of networks) {
    const button = document.createElement('button');
    button.type = 'button';
    button.className = 'network';
    button.dataset.ssid = network.ssid;
    const bars = document.createElement('span');
    bars.className = 'bars';
    bars.setAttribute('aria-hidden', 'true');
    for (const limit of [-130,-82,-70,-55]) {
      const bar = document.createElement('i');
      if (network.rssi >= limit) bar.className = 'on';
      bars.append(bar);
    }
    const label = document.createElement('span');
    label.textContent = network.ssid;
    const info = document.createElement('small');
    info.textContent = (network.open ? 'Ouvert' : 'Protégé') + ' · ' + network.rssi + ' dBm';
    label.append(info);
    button.append(bars, label);
    button.onclick = () => {
      if (byId('ssid').value !== network.ssid) byId('password').value = '';
      byId('ssid').value = network.ssid;
      byId('open').checked = network.open;
      passwordMode();
      highlight();
      byId(network.open ? 'submit' : 'password').focus();
    };
    list.append(button);
  }
  highlight();
}

async function scan() {
  if (state.scanning) return;
  state.scanning = true;
  controls();
  text('scanText', 'Recherche des réseaux 2,4 GHz…');
  try {
    await request('scan', 'POST');
    for (let i = 0; i < 15; ++i) {
      await wait(650);
      const result = await request('scan');
      if (result.code === 202) continue;
      if (!result.data.networks || result.data.error) throw new Error('scan');
      displayNetworks(result.data.networks);
      return;
    }
    throw new Error('timeout');
  } catch (error) {
    text('scanText', error.message === '409' ? 'Radio occupée. Relance le scan dans quelques secondes.' :
      'Scan interrompu. Relance la recherche ou saisis le nom du réseau.');
  } finally { state.scanning = false; controls(); }
}

function formData() {
  const wifi = {ssid: byId('ssid').value, hostname: byId('hostname').value.toLowerCase(),
    password: byId('open').checked ? '' : byId('password').value};
  const network = {dhcp: byId('dhcp').checked};
  if (!network.dhcp) {
    for (const key of ['ip','gateway','subnet','primaryDNS','secondaryDNS']) network[key] = byId(key).value.trim();
  }
  return {version: 1, wifi, network};
}

byId('scan').onclick = scan;
byId('ssid').oninput = highlight;
byId('open').onchange = passwordMode;
byId('show').onclick = () => {
  const field = byId('password');
  field.type = field.type === 'password' ? 'text' : 'password';
  text('show', field.type === 'text' ? 'Masquer' : 'Afficher');
};
byId('dhcp').onchange = () => {
  byId('manual').disabled = byId('manual').hidden = byId('dhcp').checked;
};
byId('advanced').addEventListener('invalid', () => { byId('advanced').open = true; }, true);
byId('form').onsubmit = async event => {
  event.preventDefault();
  if (byId('submit').disabled) return;
  const data = formData();
  if (new TextEncoder().encode(data.wifi.ssid).length > 32)
    return feedback('Le nom du réseau dépasse 32 octets.', true);
  if (!/^[a-z0-9](?:[a-z0-9-]{0,30}[a-z0-9])?$/.test(data.wifi.hostname)) {
    byId('advanced').open = true;
    byId('hostname').focus();
    return feedback('Nom d’hôte invalide. Utilise des lettres, chiffres et tirets intérieurs.', true);
  }
  if (data.wifi.password && !/^[ -~]{8,63}$/.test(data.wifi.password))
    return feedback('Utilise 8 à 63 caractères ASCII imprimables pour la clé Wi-Fi.', true);
  state.sending = true;
  controls();
  feedback('Envoi des paramètres…');
  try {
    await request('wifi', 'POST', data);
    state.phase = 'testing';
    feedback('Connexion en cours… Reste sur le réseau de l’ESP32 pendant le test.');
  } catch (error) {
    const errors = {'400': 'Vérifie les champs et les adresses IPv4.', '409': 'Radio occupée. Réessaie dans quelques instants.',
      '503': 'LittleFS indisponible. Aucun fichier modifié.', '403': 'Utilise le point d’accès de la carte et http://192.168.4.1/.'};
    feedback(errors[error.message] || 'Réponse interrompue. Vérifie la connexion au point d’accès.', true);
  } finally { state.sending = false; controls(); }
};

function portal(data) {
  const first = byId('setup').hidden;
  byId('setup').hidden = false;
  byId('dashboard').hidden = true;
  const changed = state.phase !== data.phase;
  state.storage = data.storage;
  state.phase = data.phase;
  if (first) byId('hostname').value = data.hostname;
  controls();
  if (!data.storage) {
    text('scanText', 'Configuration indisponible');
    feedback('LittleFS ne peut pas être monté. Aucune donnée effacée. Consulte le moniteur série.', true);
  } else if (data.phase === 'saved') {
    state.saved = true;
    byId('password').value = '';
    feedback('Connexion réussie ! Après le redémarrage, rejoins le réseau ' + data.ssid +
      ' et ouvre http://' + data.ip + '/ ou http://' + data.hostname + '.local/.');
    byId('feedback').focus();
  } else if (changed || first) {
    if (data.phase === 'testing' || data.phase === 'joining') feedback('Test de connexion en cours…');
    else if (data.problem === 'write') feedback('Échec de l’écriture. La configuration précédente reste intacte.', true);
    else if (data.problem) feedback('Connexion impossible. Vérifie le réseau et la clé Wi-Fi, puis réessaie.', true);
    if (!byId('scan').disabled && !byId('networks').childElementCount && (first || data.phase === 'waiting')) scan();
  }
}

function dashboard(d) {
  byId('dashboard').hidden = false;
  byId('setup').hidden = true;
  text('host', d.hostname + '.local');
  text('ticks', d.ticks.toLocaleString('fr-FR'));
  text('network', d.ssid);
  text('signal', d.signal + ' dBm');
  text('localIp', d.ip);
  text('uptime', Math.floor(d.uptime / 3600) + ' h ' + Math.floor(d.uptime / 60) % 60 + ' min ' + d.uptime % 60 + ' s');
  text('minimum', kib(d.heapMin));
  text('block', kib(d.heapBlock));
  text('webName', 'Web · cœur ' + d.webCore);
  text('mainName', 'Traitements · cœur ' + d.mainCore);
  text('webStack', kib(d.webStack));
  text('mainStack', kib(d.mainStack));
  text('free', kib(d.heapFree) + ' de mémoire vive disponible.');
  for (const [id, used, total] of [['ram',d.heapTotal - d.heapFree,d.heapTotal],['fs',d.fsUsed,d.fsTotal]]) {
    text(id, total ? kib(used) + ' / ' + kib(total) : 'Indisponible');
    byId(id + 'Bar').value = total ? used * 100 / total : 0;
  }
  const samples = state.samples;
  if (samples.length && samples[samples.length - 1] > d.ticks) samples.length = 0;
  samples.push(d.ticks);
  if (samples.length > 30) samples.shift();
  const range = Math.max(12, d.ticks - samples[0]);
  byId('line').setAttribute('points', samples.map((value,i) =>
    (500 * i / Math.max(6, samples.length - 1)) + ',' + (66 - 56 * (value - samples[0]) / range)).join(' '));
}

async function poll() {
  try {
    const {data} = await request('status');
    byId('offline').hidden = true;
    text('firmware', 'Programme v' + data.version);
    if (data.portal) portal(data);
    else if (data.phase === 'online') dashboard(data);
    text('state', data.portal ? 'Point d’accès' : data.phase === 'online' ? 'Connecté' : 'Reconnexion');
    byId('state').className = data.phase === 'online' ? 'pill good' : 'pill';
  } catch {
    byId('state').className = 'pill lost';
    text('state', 'Hors ligne');
    text('offline', 'Carte injoignable. Les dernières valeurs sont conservées. Nouvelle tentative automatique…');
    byId('offline').hidden = false;
  }
  if (!state.saved) setTimeout(poll, state.phase === 'testing' ? 1000 : 2000);
}
poll();
