// Copia docs/ in src/content/docs/ così com'è, aggiungendo solo ciò che
// Starlight richiede: il `title` nel frontmatter (preso dal primo H1) e
// link relativi alle pagine generate. I .md in docs/ restano la fonte unica.
import { readFileSync, writeFileSync, mkdirSync, readdirSync, rmSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const out = join(root, 'site', 'src', 'content', 'docs');
const repo = process.env.CI_PROJECT_URL ?? '';

// File di docs/ -> sezione del sito (README.md del diario è solo un indice).
const sections = [
  { dir: 'docs/diario', to: 'diario', skip: ['README.md'] },
  { dir: 'docs', to: 'note', skip: [] },
];

const dest = (name) => (/^\d{4}-/.test(name) ? `diario/${name}` : `note/${name}`);

function convert(src, to, name) {
  let md = readFileSync(src, 'utf8');
  const m = md.match(/^# (.+)$/m);
  const title = (m?.[1] ?? name).replace(/"/g, '\\"');
  md = md.replace(/^# .+\n/m, '');
  // Link relativi tra documenti -> pagine del sito (relativi alla pagina corrente).
  md = md.replace(/\]\((?!https?:|#)([^)]+?)\.md(#[^)]*)?\)/g, (all, path, frag = '') => {
    const base = path.split('/').pop();
    if (base === 'README') return `](${repo ? `${repo}/-/blob/main/README.md${frag}` : '#'})`;
    return `](../../${dest(base).replace(/^/, '')}/${frag})`;
  });
  return `---\ntitle: "${title}"\n---\n\n${md}`;
}

rmSync(out, { recursive: true, force: true });
for (const { dir, to, skip } of sections) {
  const d = join(root, dir);
  mkdirSync(join(out, to), { recursive: true });
  for (const f of readdirSync(d)) {
    if (!f.endsWith('.md') || skip.includes(f)) continue;
    writeFileSync(join(out, to, f), convert(join(d, f), to, f.replace(/\.md$/, '')));
  }
}

// Pagine scritte a mano per il sito
const hand = join(root, 'site', 'content');
mkdirSync(out, { recursive: true });
for (const f of readdirSync(hand)) {
  writeFileSync(join(out, f), readFileSync(join(hand, f)));
}
console.log('docs sincronizzati in', out);
