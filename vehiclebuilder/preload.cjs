const { contextBridge, ipcRenderer } = require('electron');
const names = ['getSettings', 'setSettings', 'detect', 'readRom', 'readRomText', 'listCreations', 'readCreation', 'writeCreation', 'listModDefs', 'romMeshList', 'pickFolder', 'openExternal', 'showItem', 'version', 'deleteCreation', 'statCreation'];
const api = {};
for (const n of names) api[n] = (...a) => ipcRenderer.invoke('vb:' + n, ...a);
api.onCloseRequest = (fn) => ipcRenderer.on('app-close-request', () => fn());
api.closeOk = () => ipcRenderer.send('app-close-ok');
contextBridge.exposeInMainWorld('builderAPI', api);
