// 轻量 WebAssembly 加载器：直接实例化 wasm32-wasi 模块，不依赖 Emscripten 运行时。
// 模块约定导出：bb_* 桥接函数、malloc、free、memory；WASI 导入用最小桩函数满足。

const CORE_FUNCTIONS = [
  'bb_load_data', 'bb_blueprints',
  'bb_add_ship', 'bb_remove_ship', 'bb_remove_last', 'bb_clear_side', 'bb_clear_lineup',
  'bb_set_formation', 'bb_set_initial_distance', 'bb_set_spacing',
  'bb_step_initial_distance', 'bb_step_spacing', 'bb_move_ship',
  'bb_equip_fighter', 'bb_unequip_last_fighter', 'bb_action_message',
  'bb_state', 'bb_start', 'bb_restart', 'bb_return_to_setup',
  'bb_toggle_pause', 'bb_set_speed', 'bb_update', 'bb_snapshot', 'bb_report',
];

function createWasiShim() {
  let memory = null;
  const dataView = () => new DataView(memory.buffer);
  const bytes = () => new Uint8Array(memory.buffer);
  const writeU32 = (ptr, value) => dataView().setUint32(ptr >>> 0, value >>> 0, true);
  const writeU64 = (ptr, value) => dataView().setBigUint64(ptr >>> 0, BigInt(value), true);

  const make = (name) => {
    switch (name) {
      case 'proc_exit':
        return (code) => { throw new Error(`wasm proc_exit(${code})`); };
      case 'environ_sizes_get':
        return (countPtr, sizePtr) => { writeU32(countPtr, 0); writeU32(sizePtr, 0); return 0; };
      case 'args_sizes_get':
        return (argcPtr, argvSizePtr) => { writeU32(argcPtr, 0); writeU32(argvSizePtr, 0); return 0; };
      case 'environ_get':
        return () => 0;
      case 'fd_prestat_get':
      case 'fd_prestat_dir_name':
        // 没有预打开目录：必须返回 EBADF(8)，否则 wasi-libc 初始化会不断探测下一个 fd
        return () => 8;
      case 'fd_close':
      case 'fd_seek':
        return () => 8;
      case 'clock_time_get':
        return (id, precision, timePtr) => { writeU64(timePtr, 0); return 0; };
      case 'random_get':
        return (buf, len) => { bytes().fill(0, buf, buf + len); return 0; };
      case 'fd_write':
        return (fd, iovs, iovsLen, nwrittenPtr) => { writeU32(nwrittenPtr, 0); return 0; };
      case 'fd_read':
        return (fd, iovs, iovsLen, nreadPtr) => { writeU32(nreadPtr, 0); return 0; };
      default:
        // 其余 WASI 调用（fd_close / fd_seek / fd_fdstat_get 等）返回 0（成功）即可
        return () => 0;
    }
  };

  return {
    attach(m) { memory = m; },
    make,
  };
}

export async function loadWasmCore(source) {
  let arrayBuffer;
  if (typeof source === 'string' || source instanceof URL) {
    const response = await fetch(source);
    if (!response.ok) {
      throw new Error(`无法加载 wasm 模块：${source}（HTTP ${response.status}）`);
    }
    arrayBuffer = await response.arrayBuffer();
  } else if (source instanceof ArrayBuffer) {
    arrayBuffer = source;
  } else if (ArrayBuffer.isView(source)) {
    arrayBuffer = source.buffer.slice(source.byteOffset, source.byteOffset + source.byteLength);
  } else {
    throw new Error('loadWasmCore: 不支持的输入类型');
  }

  const module = await WebAssembly.compile(arrayBuffer);
  const wasi = createWasiShim();
  const importObject = {};
  for (const imp of WebAssembly.Module.imports(module)) {
    if (imp.kind === 'function') {
      if (!importObject[imp.module]) importObject[imp.module] = {};
      importObject[imp.module][imp.name] = imp.module.startsWith('wasi')
        ? wasi.make(imp.name)
        : () => 0;
    } else if (imp.kind === 'memory') {
      throw new Error(`暂不支持导入内存：${imp.module}.${imp.name}`);
    }
  }

  const instance = await WebAssembly.instantiate(module, importObject);
  const exports = instance.exports;
  const memory = exports.memory;
  if (!(memory instanceof WebAssembly.Memory)) {
    throw new Error('wasm 模块未导出 memory（请使用 --export-memory 链接）');
  }
  wasi.attach(memory);

  // reactor 模型：主动执行静态构造函数（如有）
  if (typeof exports._initialize === 'function') {
    exports._initialize();
  } else if (typeof exports.__wasm_call_ctors === 'function') {
    exports.__wasm_call_ctors();
  }

  const encoder = new TextEncoder();
  const decoder = new TextDecoder('utf-8');

  const pick = (name) => exports[name] || exports['_' + name];
  const requireFn = (name) => {
    const fn = pick(name);
    if (typeof fn !== 'function') {
      throw new Error(`wasm 模块缺少导出函数：${name}`);
    }
    return fn;
  };

  const core = {
    raw: exports,
    get memory() { return memory; },
    _malloc: requireFn('malloc'),
    _free: requireFn('free'),
    UTF8ToString(ptr) {
      if (!ptr) return '';
      const heap = new Uint8Array(memory.buffer);
      let end = ptr >>> 0;
      while (heap[end] !== 0) ++end;
      return decoder.decode(heap.subarray(ptr >>> 0, end));
    },
    lengthBytesUTF8(text) {
      return encoder.encode(text).length;
    },
    stringToUTF8(text, ptr, maxBytes) {
      const encoded = encoder.encode(text);
      const heap = new Uint8Array(memory.buffer);
      const count = Math.min(encoded.length, Math.max(0, maxBytes - 1));
      heap.set(encoded.subarray(0, count), ptr >>> 0);
      heap[(ptr >>> 0) + count] = 0;
      return count;
    },
  };
  for (const name of CORE_FUNCTIONS) {
    core['_' + name] = requireFn(name);
  }
  return core;
}
