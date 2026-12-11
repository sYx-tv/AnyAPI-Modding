// Anymaker Vehicle Builder: Electron main process. All file access lives here;
// the page talks to it through the small API in preload.cjs.
const { app, BrowserWindow, ipcMain, dialog, shell, Menu } = require('electron');
const path = require('path');
const fs = require('fs');
const backend = require('./backend.cjs');

let win;
function createWindow() {
  win = new BrowserWindow({
    width: 1600, height: 960, minWidth: 1100, minHeight: 680,
    backgroundColor: '#14171c', title: 'Anymaker Vehicle Builder', show: false,
    icon: path.join(__dirname, 'src', 'icon.png'),
    webPreferences: { preload: path.join(__dirname, 'preload.cjs'), contextIsolation: true, nodeIntegration: false, sandbox: false },
  });
  Menu.setApplicationMenu(null);
  win.once('ready-to-show', () => { win.maximize(); win.show(); });
  win.loadFile(path.join(__dirname, 'src', 'index.html'));
  win.webContents.on('before-input-event', (e, input) => {
    if (input.type === 'keyDown' && input.key === 'F12') win.webContents.toggleDevTools();
  });
  let closing = false;
  win.on('close', (e) => {
    if (closing) return;
    e.preventDefault();
    win.webContents.send('app-close-request');
  });
  ipcMain.removeAllListeners('app-close-ok');
  ipcMain.on('app-close-ok', () => { closing = true; win.close(); });
}

const settingsFile = () => path.join(app.getPath('userData'), 'settings.json');
backend.configure({ settingsFile, appData: () => app.getPath('appData') });

for (const [name, fn] of Object.entries(backend.api)) ipcMain.handle('vb:' + name, (_e, ...args) => fn(...args));
ipcMain.handle('vb:pickFolder', async (_e, title) => {
  const r = await dialog.showOpenDialog(win, { title: title || 'Pick a folder', properties: ['openDirectory'] });
  return r.canceled ? null : r.filePaths[0];
});
ipcMain.handle('vb:openExternal', (_e, url) => { if (/^(https?:|steam:)/.test(url)) shell.openExternal(url); });
ipcMain.handle('vb:showItem', (_e, p) => { if (p && fs.existsSync(p)) shell.showItemInFolder(p); });
ipcMain.handle('vb:version', () => app.getVersion());

app.whenReady().then(createWindow);
app.on('window-all-closed', () => app.quit());
