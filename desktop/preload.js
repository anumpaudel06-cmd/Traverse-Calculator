const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('electronBridge', {
  callBackend: (reqJsonStr) => ipcRenderer.invoke('backend:call', reqJsonStr),
  pickTextFile: (filters) => ipcRenderer.invoke('dialog:pickTextFile', filters),
  pickBinaryFile: () => ipcRenderer.invoke('dialog:pickBinaryFile'),
  saveBinaryFile: (defaultName, base64, filters) => ipcRenderer.invoke('dialog:saveBinaryFile', defaultName, base64, filters),
  printPage: () => ipcRenderer.invoke('window:print')
});
