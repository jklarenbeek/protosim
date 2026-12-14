import { download } from './files.mjs';

const oscillator = [
  '#include <Arduino.h>',
  '',
  '// Uno D9 drives the RC network. A0 reads the capacitor.',
  'void setup() { pinMode(9, OUTPUT); }',
  'void loop() {',
  '  int sample = analogRead(A0);',
  '  if (sample < 341) digitalWrite(9, HIGH);',
  '  if (sample > 682) digitalWrite(9, LOW);',
  '}',
].join('\n');

export function sketch({ item, directory, apply }) {
  const $ = (id) => document.getElementById(id);
  if (!$('compiler')) return () => {};
  let job, timer, elf;
  const report = (msg) => {
    $('compilerLog').textContent = msg;
  };
  const stop = () => {
    clearTimeout(timer);
    job?.terminate();
    job = null;
    $('compile').textContent = 'Compile & run';
    $('code').readOnly = false;
    $('core').disabled = false;
  };
  function reset() {
    stop();
    elf = null;
    $('custom').hidden = true;
    $('saveElf').disabled = $('bundled').disabled = true;
    report('Using the bundled firmware.');
  }
  reset();
  $('code').value =
    item.id === 'feedback'
      ? oscillator
      : [
          '#include <Arduino.h>',
          'void setup() {',
          '  Serial.begin(115200);',
          '  Serial.println("Hello from my Uno!");',
          '}',
          'void loop() {}',
        ].join('\n');
  $('bundled').onclick = () => {
    reset();
    apply(null);
  };
  $('saveElf').onclick = () => download(item.id + '.elf', elf, 'application/octet-stream');
  $('saveCode').onclick = () => download(item.id + '.cpp', $('code').value, 'text/plain;charset=utf-8');
  $('compile').onclick = () => {
    if (job) {
      stop();
      report('Compilation cancelled.');
      return;
    }
    report('Downloading and checking the Uno compiler…');
    try {
      const worker = (job = new Worker(directory + 'compiler.mjs', { type: 'module' }));
      $('compile').textContent = 'Cancel';
      $('code').readOnly = true;
      $('core').disabled = true;
      timer = setTimeout(() => {
        stop();
        report('Compilation timed out. Try a smaller program.');
      }, 90000);
      worker.onerror = (event) => {
        if (worker !== job) return;
        stop();
        report(event.message || 'Unable to start the compiler.');
      };
      worker.onmessage = ({ data }) => {
        if (worker !== job) return;
        if (data.stage) {
          report('Building with ' + data.stage + '…');
          return;
        }
        stop();
        if (data.error) {
          report(data.error);
          return;
        }
        elf = data.elf;
        $('saveElf').disabled = $('bundled').disabled = false;
        $('custom').hidden = false;
        report('Compiled ' + elf.length + ' bytes of ELF. Running on the current circuit.');
        apply(elf);
      };
      worker.postMessage({ source: $('code').value, arduino: $('core').value === 'arduino' });
    } catch (e) {
      stop();
      report(e.message);
    }
  };
  return reset;
}
