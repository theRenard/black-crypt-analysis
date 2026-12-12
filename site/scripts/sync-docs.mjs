// Copies docs/ into src/content/docs/, adding only what Starlight requires:
// `title` in the frontmatter (from the first H1, without the leading date) and
// relative links to the generated pages. The .md files in docs/ remain the
// single source of truth.
// Journal entries get a date-free URL (derived from the title) and stay in
// chronological order thanks to the YYYY-MM-DD.md file name.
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
// "12 December 2026 — Title" -> "Title"
const noDate = (t) => t.replace(/^\d{1,2}\s+\p{L}+\s+\d{4}\s*[—–-]\s*/u, '');
const slugify = (t) =>
  t.normalize('NFD').replace(/[̀-ͯ]/g, '').toLowerCase()
    .replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 60);

// First pass: map file name -> final URL
const diaryDir = join(root, 'docs', 'diary');
const diary = readdirSync(diaryDir).filter((f) => /^\d{4}-\d{2}-\d{2}\.md$/.test(f)).sort();
const target = {};
diary.forEach((f, i) => {
  const stem = f.replace(/\.md$/, '');
  target[stem] = `diary/${slugify(noDate(h1(read(join(diaryDir, f)), stem)))}`;
});
const noteFiles = readdirSync(join(root, 'docs')).filter((f) => f.endsWith('.md'));
noteFiles.forEach((f) => (target[f.replace(/\.md$/, '')] = `notes/${f.replace(/\.md$/, '')}`));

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
mkdirSync(join(out, 'diary'), { recursive: true });
mkdirSync(join(out, 'notes'), { recursive: true });
// Note images (docs/img): same relative locations as docs/*.md
if (existsSync(join(root, 'docs', 'img'))) cpSync(join(root, 'docs', 'img'), join(out, 'notes', 'img'), { recursive: true });

diary.forEach((f, i) => {
  const stem = f.replace(/\.md$/, '');
  const slug = target[stem].split('/')[1];
  writeFileSync(join(out, 'diary', `${slug}.md`),
    convert(join(diaryDir, f), stem, `sidebar:\n  order: ${i + 1}\n`));
});
for (const f of noteFiles) {
  writeFileSync(join(out, 'notes', f), convert(join(root, 'docs', f), f.replace(/\.md$/, '')));
}

// Hand-written pages; {{DIARY_FIRST}} -> first journal entry
const hand = join(root, 'site', 'content');
const first = diary.length ? target[diary[diary.length - 1].replace(/\.md$/, '')] : '';
for (const f of readdirSync(hand)) {
  writeFileSync(join(out, f), read(join(hand, f)).replaceAll('{{DIARY_LATEST}}', first));
}
console.log('docs synced to', out);
