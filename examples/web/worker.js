// Runs tclsh with a script, its arguments and its input, sending back what it prints. It runs in a
// worker, so a script that never ends can be stopped by ending the worker. Asked for the version
// instead, it sends back MicroTCL's version.
import createTclsh from './tclsh.mjs';

// Compiled once, then started afresh for each run.
const wasm = WebAssembly.compileStreaming(fetch('tclsh.wasm'));

onmessage = async (event) => {
    const { script, args, input, version } = event.data;
    const bytes = new TextEncoder().encode(input || '');
    let read = 0;
    const tclsh = await createTclsh({
        print: (text) => postMessage({ type: 'stdout', text }),
        printErr: (text) => postMessage({ type: 'stderr', text }),
        stdin: () => (read < bytes.length ? bytes[read++] : null),
        instantiateWasm: (imports, done) => {
            wasm.then((module) => WebAssembly.instantiate(module, imports)).then((instance) => done(instance));
            return {};
        },
    });
    if (version) {
        // Like 2003001 for 2.3.1.
        const number = tclsh._TCL_GetVersion();
        postMessage({ type: 'version', text: `${Math.floor(number / 1000000)}.${Math.floor(number / 1000) % 1000}.${number % 1000}` });
        return;
    }
    tclsh.FS.writeFile('/main.tcl', script);
    let code;
    try {
        code = tclsh.callMain(['main.tcl', ...args]);
    }
    catch (error) {
        code = (typeof error.status === 'number') ? error.status : 1;
        if (typeof error.status !== 'number') {
            postMessage({ type: 'stderr', text: String(error) });
        }
    }
    postMessage({ type: 'exit', code });
};
