/* Ada Beta 2 frontend, based on the supplied Ada Compiler IDE HTML */
'use strict';

let files = [];
let activeIndex = -1;
let modalMode = null;
let renameIndex = -1;
let dirty = false;
let previewActions = [];

const fileList = document.getElementById('fileList');
const fileCount = document.getElementById('fileCount');
const tabs = document.getElementById('tabs');
const code = document.getElementById('code');
const lineNumbers = document.getElementById('lineNumbers');
const consoleBody = document.getElementById('consoleBody');
const statusBadge = document.getElementById('statusBadge');
const overlay = document.getElementById('overlay');
const modalTitle = document.getElementById('modalTitle');
const modalDesc = document.getElementById('modalDesc');
const modalInput = document.getElementById('modalInput');
const modalOk = document.getElementById('modalOk');
const modalCancel = document.getElementById('modalCancel');
const toast = document.getElementById('toast');
const highlightCode = document.getElementById('highlightCode');
const terminalInput = document.getElementById('terminalInput');
const previewOverlay = document.getElementById('previewOverlay');
const previewContent = document.getElementById('previewContent');

const ICON_FILE = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><path d="M14 2v6h6"/></svg>`;
const ICON_RENAME = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 20h9"/><path d="M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4z"/></svg>`;
const ICON_DEL = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 6h18M8 6V4h8v2M6 6l1 14h10l1-14"/></svg>`;
const ICON_PLUS = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 5v14M5 12h14"/></svg>`;
const ICON_PLAY = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M5 3l14 9-14 9V3z"/></svg>`;
const ICON_OPEN = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 7h7l2 2h9v11H3z"/><path d="M3 7V5h7l2 2"/></svg>`;
const ICON_SAVE = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M5 3h12l4 4v14H3V3z"/><path d="M7 3v6h10V3M7 21v-8h10v8"/></svg>`;
const ICON_GIT = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="6" cy="6" r="2"/><circle cx="18" cy="18" r="2"/><path d="M6 8v3a5 5 0 0 0 5 5h5M14 13l4 3-4 3"/></svg>`;
const ICON_BUTTON = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="5" width="18" height="14" rx="3"/><path d="M8 12h8"/></svg>`;
const ICON_TEXT = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M4 6h16M12 6v13M8 19h8"/></svg>`;
const ICON_IMAGE = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="8.5" cy="9" r="1.5"/><path d="m21 15-5-5L5 20"/></svg>`;
const ICON_STYLE = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M4 6h16M4 12h16M4 18h16"/><circle cx="9" cy="6" r="2"/><circle cx="15" cy="12" r="2"/></svg>`;
const ICON_FUNCTION = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M8 4H5v16h3M16 4h3v16h-3M14 8l-4 8"/></svg>`;
const ICON_COMMENT = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M20 11.5a7.5 7.5 0 0 1-8 7.5 9 9 0 0 1-4-.9L4 20l1.2-3.3A7 7 0 0 1 4 12c0-4 3.6-7 8-7s8 2.7 8 6.5z"/><path d="M8 12h8"/></svg>`;

function nativeSend(type, data = {}) {
  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.postMessage({ type, data });
  } else {
    log('Нативная связь недоступна: приложение запущено вне Ada Beta 2.exe', 'err');
  }
}

function escapeHtml(s) {
  return String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
}

function activeFile() { return files[activeIndex] || null; }
function currentName() { return activeFile()?.name || ''; }

function defaultTemplate(name) {
  return `Ada ("${name}")\n\n\nAda ("${name}")\n`;
}

function renderSidebar() {
  fileList.innerHTML = '';
  files.forEach((f, i) => {
    const el = document.createElement('div');
    el.className = 'file-item' + (i === activeIndex ? ' active' : '');
    el.innerHTML = `<span class="ico">${ICON_FILE}</span><span class="name">${escapeHtml(f.name)}</span><span class="actions"><button class="icon-btn" title="Переименовать" data-act="rename">${ICON_RENAME}</button><button class="icon-btn del" title="Удалить" data-act="del">${ICON_DEL}</button></span>`;
    el.addEventListener('click', e => {
      const act = e.target.closest('[data-act]')?.dataset.act;
      if (act === 'rename') return openRename(i);
      if (act === 'del') return deleteFile(i);
      setActive(i);
    });
    fileList.appendChild(el);
  });
  fileCount.textContent = String(files.length);
}

function renderTabs() {
  tabs.innerHTML = '';
  files.forEach((f, i) => {
    const t = document.createElement('div');
    t.className = 'tab' + (i === activeIndex ? ' active' : '');
    t.innerHTML = `<span class="dot${f.dirty ? ' dirty' : ''}"></span>${escapeHtml(f.name)}<span class="x" data-close="${i}">×</span>`;
    t.addEventListener('click', e => {
      if (e.target.dataset.close !== undefined) { e.stopPropagation(); deleteFile(i); }
      else setActive(i);
    });
    tabs.appendChild(t);
  });
}

function syntaxLine(line) {
  const escaped = escapeHtml(line);
  return escaped.replace(/(\/\/.*$)|("(?:[^"\\]|\\.)*")|(\b(?:Ada|button|printer|image|color|position|size|click|function|open|create|file|page|path)\b)|(\b\d+(?:\.\d+)?\b)|([{}])/g,
    (m, comment, str, kw, num, brace) => {
      if (comment) return `<span style="color:#59657a;font-style:italic">${comment}</span>`;
      if (str) return `<span style="color:#e9a0a7">${str}</span>`;
      if (kw) {
        const map = {Ada:'#c792ea',button:'#5b8def',printer:'#f78c6c',image:'#f5c451',color:'#39c4bb',position:'#39c4bb',size:'#39c4bb',click:'#3ddc97',function:'#c792ea',open:'#3ddc97',create:'#3ddc97',file:'#3ddc97',page:'#3ddc97',path:'#3ddc97'};
        return `<span style="color:${map[kw]};font-weight:600">${kw}</span>`;
      }
      if (num) return `<span style="color:#f5a16c">${num}</span>`;
      if (brace) return `<span style="color:#ef5b5b;font-weight:700">${brace}</span>`;
      return m;
    });
}

function renderCode() {
  const f = activeFile();
  code.value = f ? f.content : '';
  updateLineNumbers();
  updateHighlight();
  const path = document.getElementById('activePath');
  if (path) path.textContent = f ? `Проект  /  ${f.name}${f.dirty ? '  •' : ''}` : 'Нет открытого файла';
  const title = document.getElementById('activeTabTitle');
  if (title) title.textContent = f?.name || 'Нет открытого файла';
}

function updateHighlight() {
  if (!highlightCode) return;
  const lines = code.value.split('\n');
  highlightCode.innerHTML = lines.map(l => syntaxLine(l) || ' ').join('\n');
  highlightCode.scrollTop = code.scrollTop;
  highlightCode.scrollLeft = code.scrollLeft;
}

function updateLineNumbers() {
  const lines = code.value.split('\n').length;
  lineNumbers.textContent = Array.from({length: lines}, (_, i) => i + 1).join('\n');
}

function renderAll() { renderSidebar(); renderTabs(); renderCode(); }

function setActive(i) {
  if (i < 0 || i >= files.length) return;
  if (activeIndex >= 0 && files[activeIndex]?.dirty) nativeSend('save', { file: files[activeIndex] });
  activeIndex = i;
  renderAll();
  nativeSend('activate', { name: files[i].name });
}

function openNew() {
  modalMode = 'new';
  modalTitle.textContent = 'Новый файл';
  modalDesc.textContent = 'Введите имя файла с расширением .ada';
  modalInput.value = '';
  modalInput.placeholder = 'main.ada';
  modalOk.textContent = 'Создать';
  overlay.classList.add('show');
  modalInput.focus();
}

function openRename(i) {
  modalMode = 'rename'; renameIndex = i;
  modalTitle.textContent = 'Переименовать файл';
  modalDesc.textContent = 'Новое имя для ' + files[i].name;
  modalInput.value = files[i].name;
  modalOk.textContent = 'Переименовать';
  overlay.classList.add('show'); modalInput.focus(); modalInput.select();
}

function openGitCommit() {
  modalMode = 'git'; renameIndex = -1;
  modalTitle.textContent = 'Git коммит';
  modalDesc.textContent = 'Введите сообщение коммита';
  modalInput.value = '';
  modalInput.placeholder = 'Обновление кода Ada';
  modalOk.textContent = 'Создать коммит';
  overlay.classList.add('show'); modalInput.focus();
}

function deleteFile(i) {
  if (!files[i]) return;
  nativeSend('delete', { path: files[i].path, name: files[i].name });
  log(`Удалён файл: ${files[i].name}`, 'warn');
}

modalCancel.addEventListener('click', closeModal);
overlay.addEventListener('click', e => { if (e.target === overlay) closeModal(); });
function closeModal() { overlay.classList.remove('show'); modalInput.blur(); }

modalOk.addEventListener('click', () => {
  const val = modalInput.value.trim();
  if (!val && modalMode !== 'git') return;
  if (modalMode === 'new') {
    const name = val.toLowerCase().endsWith('.ada') ? val : val + '.ada';
    if (files.some(f => f.name.toLowerCase() === name.toLowerCase())) { showToast('Файл с таким именем уже существует', 'err'); return; }
    nativeSend('create', { name, content: defaultTemplate(name) });
  } else if (modalMode === 'rename') {
    if (renameIndex < 0) return;
    const oldName = files[renameIndex].name;
    const oldExt = oldName.includes('.') ? oldName.slice(oldName.lastIndexOf('.')) : '.ada';
    const name = val.includes('.') ? val : val + oldExt;
    if (files.some((f, i) => i !== renameIndex && f.name.toLowerCase() === name.toLowerCase())) { showToast('Имя уже используется', 'err'); return; }
    nativeSend('rename', { path: files[renameIndex].path, name });
  } else if (modalMode === 'git') {
    nativeSend('git', { command: 'commit', message: val || 'Обновление кода Ada' });
  }
  closeModal();
});

modalInput.addEventListener('keydown', e => {
  if (e.key === 'Enter') modalOk.click();
  if (e.key === 'Escape') closeModal();
});

code.addEventListener('input', () => {
  if (files[activeIndex]) {
    files[activeIndex].content = code.value;
    files[activeIndex].dirty = true;
    dirty = true;
    renderTabs();
    const path = document.getElementById('activePath');
    if (path) path.textContent = `Проект  /  ${files[activeIndex].name}  •`;
  }
  updateLineNumbers(); updateHighlight();
});
code.addEventListener('scroll', () => {
  lineNumbers.scrollTop = code.scrollTop;
  if (highlightCode) { highlightCode.scrollTop = code.scrollTop; highlightCode.scrollLeft = code.scrollLeft; }
});
code.addEventListener('keydown', e => {
  if (e.key === 'Tab') {
    e.preventDefault();
    const start = code.selectionStart, end = code.selectionEnd;
    code.setRangeText('   ', start, end, 'end');
    code.dispatchEvent(new Event('input'));
  }
});

function readQuoted(line) {
  const out = [];
  const re = /"((?:[^"\\]|\\.)*)"/g;
  let m;
  while ((m = re.exec(line))) out.push(m[1].replace(/\\"/g, '"').replace(/\\\\/g, '\\'));
  return out;
}

function validateAda(file) {
  const raw = file.content.replace(/\r/g, '').split('\n');
  const lines = raw.map((text, i) => ({text: text.replace(/\/\/.*$/, '').trim(), original: text, no: i + 1})).filter(x => x.text);
  const errors = [], elements = [];
  const expected = `Ada ("${file.name}")`;
  if (lines.length < 2) return {errors: [{line: 1, message: 'Файл должен содержать первую и последнюю строки Ada'}], elements};
  if (lines[0].text !== expected) errors.push({line: lines[0].no, message: `Первая строка должна быть ${expected}`});
  if (lines.at(-1).text !== expected) errors.push({line: lines.at(-1).no, message: `Последняя строка должна быть ${expected}`});
  let i = 1, end = lines.length - 1;
  while (i < end) {
    const l = lines[i];
    let m = l.text.match(/^(button|printer|image)\s*\(\s*"([^"]*)"\s*\)$/);
    if (!m) { errors.push({line: l.no, message: 'Неизвестная команда отображения'}); i++; continue; }
    const el = {kind: m[1], text: m[2], color: '', position: {X: null, Y: null, Z: null}, size: {X: 1, Y: 1, Z: 1}, actions: []};
    i++;
    if (i < end && lines[i].text === '}') {
      i++;
      let closed = false;
      while (i < end) {
        const st = lines[i];
        if (st.text === '}') { closed = true; i++; break; }
        const c = st.text.match(/^color\s*\(\s*"([^"]+)"\s*\)$/);
        const p = st.text.match(/^position\s+"([XYZ])"\s*\(\s*"(-?\d+(?:\.\d+)?)"\s*\)$/);
        const z = st.text.match(/^size\s+"([XYZ])"\s*\(\s*"(\d+(?:\.\d+)?)"\s*\)$/);
        if (c) el.color = c[1];
        else if (p) el.position[p[1]] = Number(p[2]);
        else if (z) el.size[z[1]] = Number(z[2]);
        else errors.push({line: st.no, message: 'Неизвестная строка блока стилей'});
        i++;
      }
      if (!closed) errors.push({line: l.no, message: 'Не закрыт блок стилей'});
    }
    if (i < end && lines[i].text === '("function")') {
      i++;
      if (i >= end || lines[i].text !== '}') errors.push({line: l.no, message: 'После function ожидалась }'});
      else {
        i++;
        let closed = false;
        while (i < end) {
          const fn = lines[i];
          if (fn.text === '}') { closed = true; i++; break; }
          const q = readQuoted(fn.text);
          const act = fn.text.match(/^click\s*=\s*/);
          if (!act || !q.length) errors.push({line: fn.no, message: 'Неизвестная функция'});
          else if (q[0].startsWith('open page:')) el.actions.push({type: 'open', value: q[0].slice(10).trim()});
          else if (q[0].startsWith('create file:') && q.length > 1 && q[1].startsWith('path:'))
            el.actions.push({type: 'create', name: q[0].slice(12).trim(), path: q[1].slice(5).trim()});
          else errors.push({line: fn.no, message: 'Действие click не распознано'});
          i++;
        }
        if (!closed) errors.push({line: l.no, message: 'Не закрыт блок функций'});
      }
    }
    elements.push(el);
  }
  return {errors, elements};
}

function compileActive() {
  const f = activeFile();
  if (!f) { showToast('Нет открытого файла', 'err'); return; }
  statusBadge.textContent = 'Компиляция...';
  statusBadge.style.color = 'var(--warn)';
  if (window.chrome?.webview) nativeSend('save', {file: f});
  log(`Ada compiler 2.0 ${f.name}`, 'info');
  const result = validateAda(f);
  if (result.errors.length) {
    result.errors.forEach(e => log(`Строка ${e.line}: ${e.message}`, 'err'));
    statusBadge.textContent = 'Ошибка'; statusBadge.style.color = 'var(--danger)';
    showToast(`Ошибки компиляции: ${result.errors.length}`, 'err');
    return;
  }
  if (window.chrome?.webview) {
    nativeSend('compile', {name:f.name, content:f.content, elements:result.elements});
    return;
  }
  compileSucceeded(result.elements, f.name);
}

function compileSucceeded(elements, name) {
  log(`[${name}] компиляция успешна`, 'ok');
  log(`[${name}] 0 ошибок, 0 предупреждений`, 'ok');
  statusBadge.textContent = 'Успех'; statusBadge.style.color = 'var(--ok)';
  showToast('Компиляция успешна', 'ok');
  showPreview(elements);
}

function colorValue(c, fallback) {
  const names = {white:'#ffffff',black:'#101116',red:'#ef5b5b',green:'#3ddc97',blue:'#5b8def',yellow:'#f5c451',orange:'#ff9933',purple:'#7c5cff',violet:'#9966ff',pink:'#ff77bb',gray:'#888888',grey:'#888888',cyan:'#33dddd',magenta:'#ff33ff',brown:'#995533',gold:'#d4af6a',silver:'#cccccc',navy:'#112244',teal:'#229999',lime:'#99ff33',beige:'#eeddaa'};
  return names[(c || '').toLowerCase()] || (/^#[0-9a-f]{6}$/i.test(c || '') ? c : fallback);
}

function showPreview(elements) {
  previewActions = [];
  previewContent.innerHTML = '';
  const stage = document.createElement('div');
  stage.className = 'preview-stage';
  stage.style.cssText = 'position:relative;width:100%;height:100%;min-height:280px;background:#fff;border-radius:10px;overflow:hidden;color:#111';
  elements.forEach(el => {
    const node = el.kind === 'button' ? document.createElement('button') : el.kind === 'image' ? document.createElement('img') : document.createElement('div');
    if (el.kind === 'image') { node.src = el.text; node.alt = 'Ada image'; node.style.objectFit = 'contain'; }
    else node.textContent = el.text;
    const w = el.kind === 'button' ? Math.max(120, el.text.length * 9 + 36) : el.kind === 'image' ? 180 : Math.max(180, el.text.length * 10);
    const h = el.kind === 'button' ? 40 : el.kind === 'image' ? 140 : 36;
    node.style.cssText += `;position:absolute;left:${el.position.X ?? (el.kind === 'button' ? 16 : 50)}px;bottom:${el.position.Y ?? (el.kind === 'button' ? null : 50)}px;top:${el.position.Y == null ? (el.kind === 'button' ? '16px' : '50%') : 'auto'};width:${w * el.size.X}px;height:${h * el.size.Y}px;transform:${el.position.Y == null && el.kind !== 'button' ? 'translate(-50%,-50%)' : 'none'};color:${colorValue(el.color, el.kind === 'printer' ? '#101116' : '#ffffff')};background:${el.kind === 'button' ? colorValue(el.color, '#5b8def') : 'transparent'};border:${el.kind === 'button' ? '0' : 'none'};border-radius:8px;font:500 16px Inter,system-ui,sans-serif;display:grid;place-items:center`;
    if (el.kind === 'button') node.addEventListener('click', () => el.actions.forEach(a => nativeSend('run-action', a)));
    stage.appendChild(node);
    previewActions.push(el.actions);
  });
  if (!elements.length) stage.textContent = 'Компиляция завершена. В файле нет элементов для отображения.';
  previewContent.appendChild(stage);
  previewOverlay.classList.add('show');
}

document.getElementById('btnCompile').addEventListener('click', compileActive);
document.getElementById('btnNew').addEventListener('click', openNew);
document.getElementById('btnAdd').addEventListener('click', openNew);
document.getElementById('btnDeleteAll').addEventListener('click', () => { if (activeIndex >= 0) deleteFile(activeIndex); });
document.getElementById('btnOpen').addEventListener('click', () => nativeSend('open'));
document.getElementById('btnSave').addEventListener('click', () => { const f = activeFile(); if (f) nativeSend('save', {file: f}); });
document.getElementById('btnGit').addEventListener('click', openGitCommit);
document.getElementById('btnPreviewClose').addEventListener('click', () => previewOverlay.classList.remove('show'));
previewOverlay.addEventListener('click', e => { if (e.target === previewOverlay) previewOverlay.classList.remove('show'); });

// Палитра элементов
const elementMenu = document.getElementById('elementMenu');
document.getElementById('btnElements').addEventListener('click', e => { e.stopPropagation(); elementMenu.classList.toggle('show'); });
document.addEventListener('click', e => { if (!elementMenu.contains(e.target)) elementMenu.classList.remove('show'); });
const snippets = {
  button: `button ("Нажми меня")\n}\ncolor ("blue")\nposition "X" ("0")\nposition "Y" ("0")\nposition "Z" ("0")\nsize "X" ("1")\nsize "Y" ("1")\nsize "Z" ("1")\n}\n`,
  printer: `printer ("Текст на экране")\n}\ncolor ("black")\n}\n`,
  image: `image ("https://example.com/picture.png")\n}\nsize "X" ("1")\nsize "Y" ("1")\n}\n`,
  style: `}\ncolor ("blue")\nposition "X" ("0")\nposition "Y" ("0")\nposition "Z" ("0")\nsize "X" ("1")\nsize "Y" ("1")\nsize "Z" ("1")\n}\n`,
  function: `("function") \n}\nclick = ("open page: https://github.com")\n}\n`,
  comment: `// комментарий \\\n`
};
elementMenu.addEventListener('click', e => {
  const btn = e.target.closest('[data-insert]');
  if (!btn) return;
  const f = activeFile();
  if (!f) { showToast('Сначала создайте или откройте файл', 'err'); return; }
  const pos = code.selectionStart;
  code.setRangeText(snippets[btn.dataset.insert], pos, code.selectionEnd, 'end');
  code.dispatchEvent(new Event('input'));
  code.focus(); elementMenu.classList.remove('show');
  log(`Вставлен элемент: ${btn.dataset.insert}`, 'info');
});

terminalInput.addEventListener('keydown', e => {
  if (e.key === 'Enter') {
    const command = terminalInput.value.trim();
    if (!command) return;
    log(`ada> ${command}`, 'info');
    terminalInput.value = '';
    if (command.toLowerCase() === 'help') {
      log('Команды: ada install -p path: C:\\папка | ada files | ada build | git status | git log | git commit', 'info');
    } else if (command.toLowerCase() === 'ada build' || command.toLowerCase() === 'ada run') compileActive();
    else if (command.toLowerCase() === 'clear') consoleBody.innerHTML = '';
    else nativeSend('terminal', {command});
  }
});

code.addEventListener('dragover', e => { e.preventDefault(); });
code.addEventListener('drop', e => {
  e.preventDefault();
  const dropped = [...e.dataTransfer.files].map(f => ({name:f.name, path:f.path || ''}));
  if (dropped.length) nativeSend('drop-files', {files:dropped});
});

function log(msg, type = 'info') {
  const time = new Date().toTimeString().slice(0, 8);
  const line = document.createElement('div');
  line.className = 'log-line ' + type;
  line.innerHTML = `<span class="time">${time}</span><span>${escapeHtml(msg)}</span>`;
  consoleBody.appendChild(line); consoleBody.scrollTop = consoleBody.scrollHeight;
}
function showToast(msg, type = 'ok') {
  toast.textContent = msg; toast.className = 'toast show ' + type;
  clearTimeout(showToast._t); showToast._t = setTimeout(() => toast.className = 'toast ' + type, 2200);
}

function receiveNative(msg) {
  if (msg.type === 'state') {
    files = msg.files || [];
    activeIndex = msg.activeIndex ?? (files.length ? 0 : -1);
    renderAll();
    if (msg.workspace) log(`Рабочая папка: ${msg.workspace}`, 'info');
  } else if (msg.type === 'file-created' || msg.type === 'file-opened' || msg.type === 'file-renamed' || msg.type === 'file-saved' || msg.type === 'files-updated') {
    if (msg.files) { files = msg.files; activeIndex = msg.activeIndex ?? activeIndex; renderAll(); }
    if (msg.message) log(msg.message, 'ok');
    if (msg.toast) showToast(msg.toast, 'ok');
  } else if (msg.type === 'error') {
    log(msg.message || 'Ошибка', 'err'); showToast(msg.message || 'Ошибка', 'err');
  } else if (msg.type === 'terminal-output') {
    log(msg.text || '', msg.ok === false ? 'err' : 'info');
  } else if (msg.type === 'action-result') {
    log(msg.message || 'Действие выполнено', msg.ok === false ? 'err' : 'ok');
    showToast(msg.message || 'Действие выполнено', msg.ok === false ? 'err' : 'ok');
  } else if (msg.type === 'compile-result') {
    if (msg.ok) compileSucceeded(msg.elements || [], msg.name || currentName());
    else {
      (msg.errors || []).forEach(e => log(`Строка ${e.line}: ${e.message}`, 'err'));
      statusBadge.textContent = 'Ошибка'; statusBadge.style.color = 'var(--danger)';
      showToast(`Ошибки компиляции: ${(msg.errors || []).length}`, 'err');
    }
  } else if (msg.type === 'git-output') {
    log(msg.text || '', msg.ok === false ? 'err' : 'ok');
    statusBadge.textContent = msg.ok === false ? 'Git ошибка' : 'Git';
    statusBadge.style.color = msg.ok === false ? 'var(--danger)' : 'var(--ok)';
  }
}

if (window.chrome?.webview) {
  window.chrome.webview.addEventListener('message', e => receiveNative(e.data));
  nativeSend('ready');
} else {
  files = [{name:'example.ada', content:defaultTemplate('example.ada'), path:'', dirty:false}];
  activeIndex = 0; renderAll();
  log('Предпросмотр интерфейса. Запустите Ada Beta 2.exe для файловой системы и Git.', 'warn');
}
