// Copia docs/ in src/content/docs/ aggiungendo solo ciò che Starlight richiede:
// `title` nel frontmatter (dal primo H1, senza la data iniziale) e link relativi
// alle pagine generate. I .md in docs/ restano la fonte unica.
// Le voci del diario hanno URL senza data (ricavato dal titolo) e restano in
// ordine cronologico grazie al nome file AAAA-MM-GG.md.
import { readFileSync, writeFileSync, mkdirSync, readdirSync, rmSync, cpSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const out = join(root, 'site', 'src', 'content', 'docs');
const repo = process.env.GITHUB_REPOSITORY
  ? `https://github.com/${process.env.GITHUB_REPOSITORY}`
  : process.env.CI_PROJECT_URL ?? '';
const blob = process.env.GITHUB_REPOSITORY ? 'blob/main' : '-/blob/main';

const read = (p) => readFileSync(p, 'utf8');
const h1 = (md, fallback) => md.match(/^# (.+)$/m)?.[1] ?? fallback;
// "12 dicembre 2026 — Titolo" -> "Titolo"
const noDate = (t) => t.replace(/^\d{1,2}\s+\p{L}+\s+\d{4}\s*[—–-]\s*/u, '');
const slugify = (t) =>
  t.normalize('NFD').replace(/[̀-ͯ]/g, '').toLowerCase()
    .replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 60);

// Prima passata: mappa nome file -> URL finale
const diarioDir = join(root, 'docs', 'diario');
const diario = readdirSync(diarioDir).filter((f) => /^\d{4}-\d{2}-\d{2}\.md$/.test(f)).sort();
const target = {};
diario.forEach((f, i) => {
  const stem = f.replace(/\.md$/, '');
  target[stem] = `diario/${slugify(noDate(h1(read(join(diarioDir, f)), stem)))}`;
});
const noteFiles = readdirSync(join(root, 'docs')).filter((f) => f.endsWith('.md'));
noteFiles.forEach((f) => (target[f.replace(/\.md$/, '')] = `note/${f.replace(/\.md$/, '')}`));

function convert(src, name, extra = '') {
  let md = read(src);
  const title = noDate(h1(md, name)).replace(/"/g, '\\"');
  md = md.replace(/^# .+\n/m, '');
  md = md.replace(/\]\((?!https?:|#)([^)]+?)\.md(#[^)]*)?\)/g, (all, path, frag = '') => {
    const base = path.split('/').pop();
    if (base === 'README') return `](${repo ? `${repo}/${blob}/README.md${frag}` : '#'})`;
    return target[base] ? `](../../${target[base]}/${frag})` : all;
  });
  return `---\ntitle: "${title}"\n${extra}---\n\n${md}`;
}

rmSync(out, { recursive: true, force: true });
mkdirSync(join(out, 'diario'), { recursive: true });
mkdirSync(join(out, 'note'), { recursive: true });
// Immagini delle note (docs/img): stesse posizioni relative di docs/*.md
if (existsSync(join(root, 'docs', 'img'))) cpSync(join(root, 'docs', 'img'), join(out, 'note', 'img'), { recursive: true });

diario.forEach((f, i) => {
  const stem = f.replace(/\.md$/, '');
  const slug = target[stem].split('/')[1];
  writeFileSync(join(out, 'diario', `${slug}.md`),
    convert(join(diarioDir, f), stem, `sidebar:\n  order: ${i + 1}\n`));
});
for (const f of noteFiles) {
  writeFileSync(join(out, 'note', f), convert(join(root, 'docs', f), f.replace(/\.md$/, '')));
}

// Pagine scritte a mano; {{DIARIO_PRIMA}} -> prima voce del diario
const hand = join(root, 'site', 'content');
const first = diario.length ? target[diario[diario.length - 1].replace(/\.md$/, '')] : '';
for (const f of readdirSync(hand)) {
  writeFileSync(join(out, f), read(join(hand, f)).replaceAll('{{DIARIO_ULTIMA}}', first));
}
console.log('docs sincronizzati in', out);
