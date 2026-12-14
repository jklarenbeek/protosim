// Optional, single-use Uno toolchain worker. Fetch the pinned npm archive
// only after a click. No project data goes into this request.
const archive = 'https://registry.npmjs.org/@horang-corp/avr-gcc-wasm/-/avr-gcc-wasm-0.2.0.tgz';
const digest = 'N7evT4c8E/9sIKVk0VbC8V+i9UTubHgY5Frxh6LB+OR8BytXmU1cE20poIY0ndj7FwqUPzy1SQfBOAWUDNyU4A==';
const decoder = new TextDecoder();
async function toolchain() {
  const response = await fetch(archive, { credentials: 'omit', referrerPolicy: 'no-referrer' });
  if (!response.ok) throw Error('Compiler download failed. Check your connection.');
  const bytes = await response.arrayBuffer();
  const hash = new Uint8Array(await crypto.subtle.digest('SHA-512', bytes));
  if (btoa(String.fromCharCode(...hash)) !== digest) throw Error('The compiler checksum does not match.');
  // The paths we use are short regular files in this one verified tar.
  // Read only into memory, never extract paths to the host filesystem.
  const tar = new Uint8Array(
    await new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer(),
  );
  const files = new Map();
  const text = (i, n) => decoder.decode(tar.subarray(i, i + n)).split('\0')[0];
  for (let i = 0; i + 512 <= tar.length && tar[i]; ) {
    const name = text(i, 100),
      size = parseInt(text(i + 124, 12), 8);
    if (!Number.isFinite(size) || size < 0 || i + 512 + size > tar.length)
      throw Error('Incomplete toolchain.');
    if (name.startsWith('package/'))
      files.set(name.slice('package/'.length), tar.subarray(i + 512, i + 512 + size));
    i += 512 + Math.ceil(size / 512) * 512;
  }
  return (name) => {
    if (!files.has(name)) throw Error('Missing compiler file ' + name);
    return files.get(name);
  };
}
async function stage(file, name, args, inputs, output) {
  postMessage({ stage: name });
  const url = URL.createObjectURL(new Blob([file('tools/' + name + '.mjs')], { type: 'text/javascript' }));
  const logs = [];
  try {
    const factory = (await import(url)).default;
    const print = (line) => {
      if (logs.length < 40) logs.push(line.slice(0, 240));
    };
    const app = await factory({
      noInitialRun: true,
      print,
      printErr: print,
      locateFile: (p) => p,
      wasmBinary: file('tools/' + name + '.wasm'),
    });
    app.FS.mkdirTree('/build');
    for (const [path, bytes] of inputs) {
      app.FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
      app.FS.writeFile(path, bytes);
    }
    const result = app.callMain(args);
    if (result) throw Error('Exit ' + result);
    return app.FS.readFile(output);
  } catch (e) {
    throw Error(name + ' · ' + (logs.join('\n') || e.message || String(e)));
  } finally {
    URL.revokeObjectURL(url);
  }
}
async function compile(source, arduino) {
  if (typeof source !== 'string' || !source.trim() || source.length > 65536)
    throw Error('Enter up to 65,536 characters.');
  const file = await toolchain();
  const manifest = JSON.parse(decoder.decode(file('assets/manifest.json')));
  const headers = manifest.headerFiles.filter((p) => p.startsWith('/arduino/') || p.startsWith('/sysroot/'));
  const cpp = '/build/sketch.cpp',
    asm = '/build/sketch.s',
    obj = '/build/sketch.o',
    elf = '/build/sketch.elf';
  const assembly = await stage(
    file,
    'cc1plus',
    [
      '-quiet',
      '-imultilib',
      'avr5',
      '-mmcu=avr5',
      '-mn-flash=1',
      '-mno-skip-bug',
      '-D__AVR_ATmega328P__',
      '-D__AVR_DEVICE_NAME__=atmega328p',
      '-DF_CPU=16000000L',
      '-DARDUINO=10819',
      '-DARDUINO_AVR_UNO',
      '-DARDUINO_ARCH_AVR',
      '-isystem',
      '/sysroot/gcc/include',
      '-isystem',
      '/sysroot/avr/include',
      '-I/arduino/core',
      '-I/arduino/variant',
      '-I/arduino/libraries/SPI/src',
      '-I/arduino/libraries/Wire/src',
      '-Os',
      '-std=gnu++11',
      '-fno-exceptions',
      '-fno-threadsafe-statics',
      '-fno-rtti',
      '-ffunction-sections',
      '-fdata-sections',
      cpp,
      '-o',
      asm,
    ],
    [[cpp, source], ...headers.map((p) => [p, file('assets/fs' + p)])],
    asm,
  );
  const object = await stage(file, 'avr-as', ['-mmcu=atmega328p', '-o', obj, asm], [[asm, assembly]], obj);
  const core = arduino
    ? [
        '/objects/core_abi.o',
        ...manifest.objectGroups.base.filter((p) => /\/(core_|lib_(SPI|Wire|twi)\.)/.test(p)),
      ]
    : [];
  const dependencies = ['/ldscripts/avr5.xn', ...manifest.libs, ...core];
  return stage(
    file,
    'avr-ld',
    [
      '-m',
      'avr5',
      '-Tdata=0x800100',
      '--gc-sections',
      '-o',
      elf,
      '/libs/crtatmega328p.o',
      obj,
      ...core,
      '-L/libs',
      '-lm',
      '-lc',
      '-lgcc',
    ],
    [[obj, object], ...dependencies.map((p) => [p, file('assets' + p)])],
    elf,
  );
}
self.onmessage = async ({ data }) => {
  try {
    const elf = await compile(data.source, data.arduino);
    postMessage({ elf }, [elf.buffer]);
  } catch (e) {
    postMessage({ error: e.message || String(e) });
  } finally {
    self.close();
  }
};
