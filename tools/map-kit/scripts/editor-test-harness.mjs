// @ts-check
import { setTimeout as delay } from 'node:timers/promises';

/**
 * Open a CDP target tab (optionally in an isolated browser context) and return
 * evaluate/wait helpers preserving caller-specified timeout, polling, and error format.
 * @param {(method: string, params?: Record<string, unknown>, sessionId?: string) => Promise<any>} rpc
 * @param {string} url
 * @param {{
 *   isolate?: boolean,
 *   timeoutMs?: number,
 *   pollMs?: number,
 *   formatTimeoutError?: (label: string, evaluate: (expression: string) => Promise<any>) => Promise<string>,
 * }} [options]
 */
export async function openEditorPage(rpc, url, options = {}) {
  const {
    isolate = false,
    timeoutMs = 30_000,
    pollMs = 80,
    formatTimeoutError,
  } = options;
  const context = isolate ? await rpc('Target.createBrowserContext', { disposeOnDetach: true }) : {};
  const { targetId } = await rpc('Target.createTarget', { url: 'about:blank', ...context });
  const { sessionId } = await rpc('Target.attachToTarget', { targetId, flatten: true });
  await rpc('Page.enable', {}, sessionId);
  await rpc('Page.navigate', { url }, sessionId);

  const evaluate = async expression => {
    const response = await rpc('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true }, sessionId);
    if (response.exceptionDetails) {
      throw new Error(response.exceptionDetails.exception?.description ?? response.exceptionDetails.text);
    }
    return response.result.value;
  };

  const wait = async (expression, label) => {
    const until = Date.now() + timeoutMs;
    while (!(await evaluate(expression))) {
      if (Date.now() > until) {
        if (formatTimeoutError) {
          throw new Error(await formatTimeoutError(label, evaluate));
        }
        const status = await evaluate("document.getElementById('validation')?.textContent ?? ''");
        throw new Error(`${label}: ${status}`);
      }
      await delay(pollMs);
    }
  };

  return { sessionId, evaluate, wait };
}

/**
 * Dispatch a File into the editor's file input via DataTransfer change event.
 * @param {{ evaluate: (expression: string) => Promise<any> }} tab
 * @param {string} text
 * @param {string} name
 * @param {{ inputId?: string, mimeType?: string }} [options]
 */
export function dispatchMapFile(tab, text, name, options = {}) {
  const { inputId = 'map-file', mimeType } = options;
  const fileArgs = mimeType
    ? `[${JSON.stringify(text)}], ${JSON.stringify(name)}, { type: ${JSON.stringify(mimeType)} }`
    : `[${JSON.stringify(text)}], ${JSON.stringify(name)}`;
  return tab.evaluate(`(() => {
    const transfer = new DataTransfer();
    const input = document.getElementById(${JSON.stringify(inputId)});
    transfer.items.add(new File(${fileArgs}));
    input.files = transfer.files;
    input.dispatchEvent(new Event('change'));
  })()`);
}

/**
 * Dispatch a map file and wait briefly for editor state settlement.
 * @param {{ evaluate: (expression: string) => Promise<any> }} tab
 * @param {string} text
 * @param {string} name
 * @param {{ settleMs?: number, inputId?: string, mimeType?: string }} [options]
 */
export async function openMapFile(tab, text, name, options = {}) {
  const { settleMs = 180, inputId = 'map-file', mimeType = 'application/json' } = options;
  await dispatchMapFile(tab, text, name, { inputId, mimeType });
  await delay(settleMs);
}

/**
 * Set an inspector field value located by exact label text and dispatch `change`.
 * @param {{ evaluate: (expression: string) => Promise<any> }} tab
 * @param {string} label
 * @param {string | number} value
 */
export function setInspectorField(tab, label, value) {
  return tab.evaluate(`(() => {
    const wrap = [...document.querySelectorAll('#inspector label')].find(item => item.firstChild.textContent === ${JSON.stringify(label)});
    if (!wrap) throw new Error('Missing field: ' + ${JSON.stringify(label)});
    const input = wrap.querySelector('input, select');
    input.value = ${JSON.stringify(String(value))};
    input.dispatchEvent(new Event('change'));
    return input.value;
  })()`);
}

/**
 * Click `#export-map`, intercept the blob download, and parse the exported JSON.
 * @param {{ evaluate: (expression: string) => Promise<any> }} tab
 * @param {{ allowNull?: boolean }} [options]
 */
export function exportEditorMap(tab, options = {}) {
  const { allowNull = true } = options;
  const retExpr = allowNull
    ? 'return download ? JSON.parse(await download.text()) : null;'
    : 'return JSON.parse(await download.text());';
  return tab.evaluate(`(async () => {
    const create = URL.createObjectURL, click = HTMLAnchorElement.prototype.click;
    let download;
    URL.createObjectURL = blob => { download = blob; return create.call(URL, blob); };
    HTMLAnchorElement.prototype.click = () => {};
    try {
      document.getElementById('export-map').click();
      ${retExpr}
    } finally {
      URL.createObjectURL = create;
      HTMLAnchorElement.prototype.click = click;
    }
  })()`);
}
