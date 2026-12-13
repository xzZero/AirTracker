import fs from 'node:fs';
import vm from 'node:vm';

// Logic.gs declares LIMITS with `var`, so it (and all functions) become context properties.
export function load() {
  const ctx = vm.createContext({});
  const file = new URL('../Logic.gs', import.meta.url);
  vm.runInContext(fs.readFileSync(file, 'utf8'), ctx, { filename: 'Logic.gs' });
  return ctx;
}
