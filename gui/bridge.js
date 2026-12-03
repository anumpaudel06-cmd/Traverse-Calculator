// Unified Bridge for Electron Desktop (IPC -> C++ backend) & Android WebView (JNI -> C++ backend)
(function () {
  const isElectron = !!(window.electronBridge && typeof window.electronBridge.callBackend === 'function');
  const isAndroid = !!(window.AndroidBridge && typeof window.AndroidBridge.nativeCall === 'function');

  async function callBackend(method, params = {}) {
    const reqStr = JSON.stringify({ method, params });
    if (isElectron) {
      return await window.electronBridge.callBackend(reqStr);
    }
    if (isAndroid) {
      const respStr = window.AndroidBridge.nativeCall(reqStr);
      return JSON.parse(respStr);
    }
    // Fallback HTTP RPC for browser dev mode
    const resp = await fetch('/api/rpc', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: reqStr
    });
    return await resp.json();
  }

  async function pickTextFile(filters) {
    if (isElectron) return await window.electronBridge.pickTextFile(filters);
    if (isAndroid) {
      const res = await pickBinaryFile();
      if (!res || !res.base64) return null;
      return { name: res.name || 'file.json', text: decodeBase64Utf8(res.base64) };
    }
    return await webPickFile(false);
  }

  async function pickBinaryFile() {
    if (isElectron) return await window.electronBridge.pickBinaryFile();
    if (isAndroid) {
      return new Promise((resolve) => {
        window.__androidFilePickResolver = (jsonStr) => {
          try {
            const p = JSON.parse(jsonStr);
            resolve(p && p.base64 ? p : null);
          } catch { resolve(null); }
        };
        window.AndroidBridge.launchFilePicker('*/*');
      });
    }
    return await webPickFile(true);
  }

  async function saveTextFile(defaultName, text, filters) {
    const b64 = encodeBase64Utf8(text);
    return await saveBinaryFile(defaultName, b64, 'application/json', filters);
  }

  async function saveBinaryFile(defaultName, base64, mime, filters) {
    if (isElectron) return await window.electronBridge.saveBinaryFile(defaultName, base64, filters);
    if (isAndroid) {
      return new Promise((resolve) => {
        window.__androidFileSaveResolver = (ok) => resolve(!!ok);
        window.AndroidBridge.launchFileSaver(defaultName, mime || 'application/octet-stream', base64);
      });
    }
    const bin = Uint8Array.from(atob(base64), c => c.charCodeAt(0));
    const blob = new Blob([bin], { type: mime || 'application/octet-stream' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = defaultName;
    a.click();
    return true;
  }

  function printPage() {
    if (isElectron && window.electronBridge.printPage) {
      window.electronBridge.printPage();
    } else if (isAndroid && window.AndroidBridge.printWebView) {
      window.AndroidBridge.printWebView();
    } else {
      window.print();
    }
  }

  function encodeBase64Utf8(str) {
    const bytes = new TextEncoder().encode(str);
    let bin = '';
    bytes.forEach(b => { bin += String.fromCharCode(b); });
    return btoa(bin);
  }

  function decodeBase64Utf8(b64) {
    const bin = atob(b64);
    const bytes = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
    return new TextDecoder().decode(bytes);
  }

  function webPickFile(asBinary) {
    return new Promise((resolve) => {
      const inp = document.createElement('input');
      inp.type = 'file';
      inp.onchange = () => {
        const f = inp.files[0];
        if (!f) { resolve(null); return; }
        const reader = new FileReader();
        reader.onload = () => {
          if (asBinary) {
            const bytes = new Uint8Array(reader.result);
            let bin = '';
            bytes.forEach(b => { bin += String.fromCharCode(b); });
            resolve({ name: f.name, base64: btoa(bin) });
          } else {
            resolve({ name: f.name, text: reader.result });
          }
        };
        if (asBinary) reader.readAsArrayBuffer(f);
        else reader.readAsText(f);
      };
      inp.click();
    });
  }

  window.AppBridge = {
    isElectron, isAndroid,
    callBackend, pickTextFile, pickBinaryFile, saveTextFile, saveBinaryFile, printPage
  };
})();
