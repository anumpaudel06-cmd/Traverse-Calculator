const { app, BrowserWindow, ipcMain, dialog } = require('electron');
const path = require('path');
const fs = require('fs');
const { spawn } = require('child_process');

let mainWin = null;
let backendProc = null;
let lineBuffer = '';
const pendingQueue = [];

function resolveBackendBinary() {
  const exeName = process.platform === 'win32' ? 'traverse_backend.exe' : 'traverse_backend';
  const candidates = [
    path.join(process.resourcesPath || '', 'bin', exeName),
    path.join(__dirname, 'bin', process.platform === 'win32' ? 'win' : 'linux', exeName),
    path.join(__dirname, 'bin', process.platform === 'win32' ? 'win32' : 'linux', exeName),
    path.join(__dirname, '..', 'build-cpp', exeName)
  ];
  for (const c of candidates) {
    if (c && fs.existsSync(c)) return c;
  }
  throw new Error('C++ backend binary not found. Checked: ' + candidates.join(', '));
}

function ensureBackendRunning() {
  if (backendProc && !backendProc.killed) return;
  const binPath = resolveBackendBinary();
  const dataDir = path.join(app.getPath('userData'), 'traverse_data');
  fs.mkdirSync(dataDir, { recursive: true });

  backendProc = spawn(binPath, ['--data-dir', dataDir], {
    stdio: ['pipe', 'pipe', 'pipe']
  });

  backendProc.stdout.on('data', (chunk) => {
    lineBuffer += chunk.toString('utf8');
    let nlIdx;
    while ((nlIdx = lineBuffer.indexOf('\n')) !== -1) {
      const line = lineBuffer.slice(0, nlIdx).trim();
      lineBuffer = lineBuffer.slice(nlIdx + 1);
      const item = pendingQueue.shift();
      if (item) {
        try {
          item.resolve(JSON.parse(line));
        } catch (err) {
          item.reject(err);
        }
      }
    }
  });

  backendProc.stderr.on('data', (d) => {
    console.error('[C++ backend]', d.toString('utf8'));
  });

  backendProc.on('exit', (code) => {
    while (pendingQueue.length) {
      pendingQueue.shift().reject(new Error(`Backend exited with code ${code}`));
    }
    backendProc = null;
  });
}

function callBackendRpc(reqJsonStr) {
  return new Promise((resolve, reject) => {
    try {
      ensureBackendRunning();
      pendingQueue.push({ resolve, reject });
      backendProc.stdin.write(reqJsonStr.replace(/\r?\n/g, ' ') + '\n');
    } catch (e) {
      reject(e);
    }
  });
}

function createWindow() {
  mainWin = new BrowserWindow({
    width: 1260,
    height: 820,
    minWidth: 760,
    minHeight: 540,
    title: 'Traverse Calculator Survey',
    icon: path.join(__dirname, '..', 'resources', 'icons', 'app_icon.png'),
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false
    }
  });

  const guiPath = fs.existsSync(path.join(__dirname, 'gui', 'index.html'))
    ? path.join(__dirname, 'gui', 'index.html')
    : path.join(__dirname, '..', 'gui', 'index.html');
  mainWin.loadFile(guiPath);
  mainWin.setMenuBarVisibility(false);
}

ipcMain.handle('backend:call', async (_ev, reqJsonStr) => {
  return await callBackendRpc(reqJsonStr);
});

ipcMain.handle('dialog:pickTextFile', async (_ev, filters) => {
  const res = await dialog.showOpenDialog(mainWin, {
    properties: ['openFile'],
    filters: filters || [{ name: 'JSON', extensions: ['json', 'travproj'] }]
  });
  if (res.canceled || !res.filePaths.length) return null;
  const p = res.filePaths[0];
  return { name: path.basename(p), text: fs.readFileSync(p, 'utf8') };
});

ipcMain.handle('dialog:pickBinaryFile', async () => {
  const res = await dialog.showOpenDialog(mainWin, {
    properties: ['openFile'],
    filters: [{ name: 'Spreadsheets', extensions: ['xlsx', 'xls', 'csv'] }, { name: 'All Files', extensions: ['*'] }]
  });
  if (res.canceled || !res.filePaths.length) return null;
  const p = res.filePaths[0];
  return { name: path.basename(p), base64: fs.readFileSync(p).toString('base64') };
});

ipcMain.handle('dialog:saveBinaryFile', async (_ev, defaultName, base64, filters) => {
  const res = await dialog.showSaveDialog(mainWin, {
    defaultPath: defaultName,
    filters: filters || [{ name: 'All Files', extensions: ['*'] }]
  });
  if (res.canceled || !res.filePath) return false;
  fs.writeFileSync(res.filePath, Buffer.from(base64, 'base64'));
  return true;
});

ipcMain.handle('window:print', () => {
  if (mainWin) mainWin.webContents.print();
});

app.whenReady().then(() => {
  ensureBackendRunning();
  createWindow();
});

app.on('window-all-closed', () => {
  if (backendProc) backendProc.kill();
  if (process.platform !== 'darwin') app.quit();
});
