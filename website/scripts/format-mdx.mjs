import { readFileSync, readdirSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const components = ['Tabs', 'Tab', 'Callout', 'Accordions', 'Accordion'];
const tagPattern = new RegExp(`^\\s*<(/?)(${components.join('|')})\\b[^>]*?(/?)>\\s*$`);
const fencePattern = /^\s*(```|~~~)/;
const unit = '  ';

class MdxFormatter {
  #output = [];
  #depth = 0;
  #run = [];

  static format(source) {
    return new MdxFormatter().#format(source);
  }

  static files(paths) {
    return paths.flatMap((path) =>
      statSync(path).isDirectory()
        ? MdxFormatter.files(readdirSync(path).map((name) => join(path, name)))
        : path.endsWith('.mdx')
          ? [path]
          : [],
    );
  }

  #format(source) {
    const lines = source.split('\n');
    let start = 0;
    if (lines[0] === '---') {
      const end = lines.indexOf('---', 1);
      this.#output.push(...lines.slice(0, end + 1));
      start = end + 1;
    }
    let inFence = false;
    for (const line of lines.slice(start)) {
      if (inFence) {
        this.#run.push(line);
        if (fencePattern.test(line)) inFence = false;
        continue;
      }
      if (fencePattern.test(line)) {
        inFence = true;
        this.#run.push(line);
        continue;
      }
      const tag = line.match(tagPattern);
      if (tag && !tag[3]) {
        this.#flush();
        if (tag[1]) {
          this.#depth -= 1;
          this.#trimBlankTail();
          this.#output.push(unit.repeat(this.#depth) + line.trim());
        } else {
          this.#output.push(unit.repeat(this.#depth) + line.trim());
          this.#depth += 1;
        }
        continue;
      }
      this.#run.push(line);
    }
    this.#flush();
    if (this.#depth !== 0) throw new Error(`unbalanced component tags (depth ${this.#depth})`);
    return this.#output.join('\n');
  }

  #flush() {
    const run = this.#run;
    this.#run = [];
    if (run.length === 0) return;
    const indents = run.filter((line) => line.trim()).map((line) => line.length - line.trimStart().length);
    const dedent = indents.length ? Math.min(...indents) : 0;
    const prefix = unit.repeat(this.#depth);
    const afterOpening = this.#depth > 0 && this.#lastIsOpeningTag();
    for (const line of run) {
      if (!line.trim()) {
        if (this.#output.at(-1) === '' || (afterOpening && this.#lastIsOpeningTag())) continue;
        this.#output.push('');
        continue;
      }
      this.#output.push(prefix + line.slice(dedent));
    }
  }

  #lastIsOpeningTag() {
    const tag = this.#output.at(-1)?.match(tagPattern);
    return Boolean(tag && !tag[1] && !tag[3]);
  }

  #trimBlankTail() {
    while (this.#output.at(-1) === '') this.#output.pop();
  }
}

const targets = process.argv.slice(2);
if (targets.length === 0) {
  console.error('usage: node scripts/format-mdx.mjs <file-or-directory>...');
  process.exit(1);
}
for (const path of MdxFormatter.files(targets)) {
  const source = readFileSync(path, 'utf8');
  const formatted = MdxFormatter.format(source);
  if (formatted !== source) {
    writeFileSync(path, formatted);
    console.log(`formatted ${path}`);
  }
}
