// The playground's page: picks an example, runs the script in worker.js, and shows what it prints.

const examples = [
    {
        name: 'Hello',
        args: 'first second',
        script: `# hello.tcl
if {$argc == 0} {
    puts "usage: $argv0 name ?name ...?"
    exit 1
}
foreach name $argv {
    puts "Hello, $name!"
}
puts [format "Greeted %d of them." $argc]
`,
    },
    {
        name: 'Procedures',
        script: `proc fib {n} {
    if {$n < 2} {
        return $n
    }
    expr {[fib [expr {$n - 1}]] + [fib [expr {$n - 2}]]}
}

for {set i 0} {$i <= 10} {incr i} {
    lappend numbers [fib $i]
}
puts "Fibonacci: [join $numbers {, }]"

proc greet {{name World} args} {
    return "Hello, $name![expr {[llength $args] ? " And $args." : ""}]"
}
puts [greet]
puts [greet Tcl friends family]
`,
    },
    {
        name: 'Lists and strings',
        script: `set fruits {banana apple cherry apple}
puts "Sorted: [lsort -unique $fruits]"
puts "Reversed: [lreverse $fruits]"
puts "Apples at: [lsearch -all $fruits apple]"

set sentence "the quick brown fox"
puts [string toupper $sentence]
puts [string map {quick slow brown red} $sentence]
foreach word [split $sentence] {
    puts [format "%-6s %2d letters" $word [string length $word]]
}
`,
    },
    {
        name: 'Control flow',
        script: `foreach n {1 2 3 4 5 6 7 8 9 10 11 12 13 14 15} {
    switch [expr {$n % 15 == 0 ? 0 : $n % 5 == 0 ? 5 : $n % 3 == 0 ? 3 : 1}] {
        0 { puts FizzBuzz }
        3 { puts Fizz }
        5 { puts Buzz }
        default { puts $n }
    }
}

if {[catch {error "something went wrong"} message]} {
    puts "Caught: $message"
}

proc counter {name} {
    upvar $name count
    incr count
}
set clicks 0
counter clicks
counter clicks
puts "Clicked $clicks times"
`,
    },
    {
        name: 'Input',
        input: 'Ada\nGrace\nLinus\n',
        script: `# Reads each line of the input, which is under "Arguments and input".
set count 0
while {[gets stdin line] >= 0} {
    incr count
    puts "$count: Hello, $line!"
}
puts "Read $count lines."
`,
    },
    {
        name: 'Maths',
        script: `puts [expr {sqrt(2)}]
puts [expr {2 ** 10}]
puts [expr {round(3.7) + int(2.9)}]
puts [format "%.3f %x %o %e" [expr {atan2(1, 1) * 4}] 255 8 12345.678]
puts [expr {max(3, 7, 5)}]
`,
    },
];

const script = document.getElementById('script');
const args = document.getElementById('args');
const input = document.getElementById('input');
const output = document.getElementById('output');
const status = document.getElementById('status');
const run = document.getElementById('run');
const stop = document.getElementById('stop');
const select = document.getElementById('examples');
const share = document.getElementById('share');

// Output past this many lines stops the script, rather than the page.
const maxLines = 10000;

let worker = null;
let lines = 0;
let started = 0;
let pending = [];

function load(example) {
    script.value = example.script;
    args.value = example.args || '';
    input.value = example.input || '';
}

// Lines are added a frame at a time, as a script can print a lot of them quickly.
function flush() {
    const fragment = document.createDocumentFragment();
    for (const { type, text } of pending) {
        const line = document.createElement('span');
        line.className = type;
        line.textContent = text + '\n';
        fragment.appendChild(line);
    }
    pending = [];
    output.appendChild(fragment);
    output.scrollTop = output.scrollHeight;
}

function print(type, text) {
    if (pending.length === 0) {
        requestAnimationFrame(flush);
    }
    pending.push({ type, text });
}

function finish(message) {
    worker = null;
    run.disabled = false;
    stop.disabled = true;
    status.textContent = message;
}

function start() {
    if (worker !== null) {
        worker.terminate();
    }
    output.textContent = '';
    pending = [];
    lines = 0;
    run.disabled = true;
    stop.disabled = false;
    status.textContent = 'Running...';
    started = performance.now();

    worker = new Worker('worker.js', { type: 'module' });
    worker.onmessage = (event) => {
        const { type, text, code } = event.data;
        if (type === 'exit') {
            worker.terminate();
            finish(`Exited with code ${code} in ${Math.round(performance.now() - started)} ms.`);
            return;
        }
        print(type, text);
        if (++lines >= maxLines) {
            worker.terminate();
            print('stderr', `Stopped after ${maxLines} lines of output.`);
            finish('Stopped.');
        }
    };
    worker.onerror = (event) => {
        print('stderr', event.message || 'The playground failed to load tclsh.');
        finish('Failed.');
    };
    worker.postMessage({
        script: script.value,
        args: args.value.split(/\s+/).filter((arg) => arg !== ''),
        input: input.value,
    });
}

// The script, arguments and input go in the link's #fragment, so they aren't sent anywhere.
function encode(text) {
    const bytes = new TextEncoder().encode(text);
    let binary = '';
    for (const byte of bytes) {
        binary += String.fromCharCode(byte);
    }
    return btoa(binary).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

function decode(text) {
    const binary = atob(text.replace(/-/g, '+').replace(/_/g, '/'));
    return new TextDecoder().decode(Uint8Array.from(binary, (c) => c.charCodeAt(0)));
}

function loadLink() {
    const params = new URLSearchParams(location.hash.slice(1));
    if (!params.has('script')) {
        return false;
    }
    try {
        load({
            script: decode(params.get('script')),
            args: params.get('args') || '',
            input: params.has('input') ? decode(params.get('input')) : '',
        });
        return true;
    }
    catch {
        return false;
    }
}

for (const [index, example] of examples.entries()) {
    select.add(new Option(example.name, String(index)));
}
select.addEventListener('change', () => load(examples[Number(select.value)]));
run.addEventListener('click', start);
stop.addEventListener('click', () => {
    worker.terminate();
    flush();
    finish('Stopped.');
});
share.addEventListener('click', async () => {
    const params = new URLSearchParams({ script: encode(script.value) });
    if (args.value !== '') {
        params.set('args', args.value);
    }
    if (input.value !== '') {
        params.set('input', encode(input.value));
    }
    history.replaceState(null, '', '#' + params.toString());
    try {
        await navigator.clipboard.writeText(location.href);
        status.textContent = 'Copied a link to the script.';
    }
    catch {
        status.textContent = 'The link to the script is in the address bar.';
    }
});

// Ctrl+Enter runs the script from any of its fields.
for (const field of [script, args, input]) {
    field.addEventListener('keydown', (event) => {
        if (event.key === 'Enter' && (event.ctrlKey || event.metaKey)) {
            event.preventDefault();
            start();
        }
    });
}

// Tab indents rather than leaving the editor.
script.addEventListener('keydown', (event) => {
    if (event.key === 'Tab' && !event.shiftKey && !event.ctrlKey && !event.metaKey) {
        event.preventDefault();
        script.setRangeText('    ', script.selectionStart, script.selectionEnd, 'end');
    }
});

if (!loadLink()) {
    load(examples[0]);
}

// The commands, in a modal rather than leaving the page. The page doesn't scroll behind it, and
// clicking outside of it closes it.
const commands = document.getElementById('commands');
document.getElementById('commands-open').addEventListener('click', (event) => {
    event.preventDefault();
    document.documentElement.classList.add('modal-is-open');
    commands.showModal();
});
document.getElementById('commands-close').addEventListener('click', () => commands.close());
commands.addEventListener('click', (event) => {
    if (event.target === commands) {
        commands.close();
    }
});
commands.addEventListener('close', () => document.documentElement.classList.remove('modal-is-open'));

// MicroTCL's version, from tclsh itself, for the footer.
const versionWorker = new Worker('worker.js', { type: 'module' });
versionWorker.onmessage = (event) => {
    document.getElementById('version').textContent = `MicroTCL ${event.data.text}. `;
    versionWorker.terminate();
};
versionWorker.postMessage({ version: true });
