import { app } from './state.js';
import { html } from './util.js';

export const paperSizes = { A4: [595.28, 841.89], Letter: [612, 792] };
const font = 'Arial, sans-serif';
const margin = 34;
const lineHeight = 13;
const pad = 6;
const segmenter = new Intl.Segmenter(undefined, { granularity: 'grapheme' });
const settings = () => {
  const c = app.company;
  return {
    name: c.company_name || 'El Paso Firing Range',
    address: c.company_address,
    contact: [c.company_phone, c.company_email].filter(Boolean).join(' | '),
    extra: [c.company_website, c.tax_id && `Tax ID: ${c.tax_id}`].filter(Boolean).join(' | '),
    logo: c.company_logo || app.logo,
  };
};

// Also used by reports that have charts or other content outside the table layout.
export function documentHeader(title, details = '') {
  const c = settings();
  return html`<header class="document-header">
    <div class="document-brand">
      <img src="${c.logo}" alt="">
      <div><strong>${c.name}</strong>
        ${[c.address, c.contact, c.extra].filter(Boolean).map((line) => html`<div>${line}</div>`)}
      </div>
    </div>
    <h1>${title}</h1>
    ${details ? html`<p>${details}</p>` : ''}
  </header>`;
}

export function documentTable(table, { namedOnly = false } = {}) {
  const headers = [...(table.tHead?.rows[0]?.cells || [])];
  const omit = (cell) => cell?.matches('.actions, .no-print, [hidden], .hidden');
  const indexes = headers.map((header, i) => (
    omit(header) || (namedOnly && !header.textContent.trim()) ? -1 : i
  )).filter((i) => i >= 0);
  const text = (cell) => {
    if (!cell) return '';
    const copy = cell.cloneNode(true);
    copy.querySelectorAll('.actions, .no-print, [hidden], .hidden, button, input, select, img, svg').forEach((el) => el.remove());
    copy.querySelectorAll('br').forEach((el) => el.replaceWith('\n'));
    copy.querySelectorAll('div, p, li').forEach((el) => { el.before('\n'); el.after('\n'); });
    return copy.textContent.split('\n').map((line) => line.trim().replace(/[ \t]+/g, ' ')).join('\n').trim();
  };
  const records = [...table.tBodies].flatMap((body) => [...body.rows]);
  const totals = [...(table.tFoot?.rows || [])];
  const count = headers.length || Math.max(0, ...records.map((row) => row.cells.length));
  const columns = headers.length ? indexes : Array.from({ length: count }, (_, i) => i);
  const read = (row) => {
    const cells = [...row.cells].flatMap((cell) => [cell, ...Array(cell.colSpan - 1).fill(null)]);
    return columns.map((i) => text(cells[i]));
  };
  return {
    columns: headers.length ? columns.map((i) => text(headers[i])) : [],
    numeric: columns.map((i) => headers[i]?.classList.contains('num') ?? false),
    rows: records.map(read),
    totals: totals.map(read),
  };
}

function loadLogo(url) {
  return new Promise((resolve) => {
    if (!url) { resolve(null); return; }
    const image = new Image();
    image.onload = () => {
      try {
        const scale = Math.min(1, 384 / Math.max(image.naturalWidth, image.naturalHeight));
        const canvas = document.createElement('canvas');
        canvas.width = Math.max(1, Math.round(image.naturalWidth * scale));
        canvas.height = Math.max(1, Math.round(image.naturalHeight * scale));
        canvas.getContext('2d').drawImage(image, 0, 0, canvas.width, canvas.height);
        resolve({ image, url: canvas.toDataURL('image/png'), width: image.naturalWidth, height: image.naturalHeight });
      } catch { resolve(null); }
    };
    image.onerror = () => resolve(null);
    image.src = url;
  });
}

function wrap(value, width, measure) {
  const lines = [];
  for (const paragraph of String(value ?? '').replace(/\r\n?/g, '\n').split('\n')) {
    let line = '';
    for (const word of paragraph.trim().split(/[^\S\u00a0]+/u)) {
      const joined = line ? `${line} ${word}` : word;
      if (measure(joined) <= width) { line = joined; continue; }
      if (line) lines.push(line);
      line = word;
      if (measure(word) <= width) continue;
      line = '';
      for (const { segment } of segmenter.segment(word)) {
        if (line && measure(line + segment) > width) { lines.push(line); line = ''; }
        line += segment;
      }
    }
    lines.push(line);
  }
  return lines;
}

// Produces the physical pages once. The preview, print and PDF use these same coordinates.
export async function layoutDocument(doc, paper = 'A4') {
  const [width, height] = paperSizes[paper];
  const contentWidth = width - margin * 2;
  const bottom = height - margin - 24;
  const style = getComputedStyle(document.documentElement);
  const [ink, muted, rule, tint] = ['ink', 'muted', 'rule', 'tint'].map((name) =>
    style.getPropertyValue(`--document-${name}`).trim());
  const company = settings();
  const logo = await loadLogo(company.logo) || await loadLogo(company.logo === app.logo ? '' : app.logo);
  const context = document.createElement('canvas').getContext('2d');
  const measure = (size, bold = false) => (value) => {
    context.font = `${bold ? 'bold ' : ''}${size}px ${font}`;
    return context.measureText(value).width;
  };
  const pages = [];
  let page, y, pageBodyTop;
  const text = (value, x, at, size, { bold = false, color = ink, align = 'left' } = {}) => {
    page.push({ kind: 'text', value, x, y: at, size, bold, color, align, width: measure(size, bold)(value) });
  };
  const rect = (x, at, w, h, color) => page.push({ kind: 'rect', x, y: at, w, h, color });
  const ruleAt = (at, color = rule) => rect(margin, at, contentWidth, .65, color);
  const paragraph = (value, size, { bold = false, color = muted, align = 'left', x = margin, max = contentWidth } = {}) => {
    for (const line of wrap(value, max, measure(size, bold))) {
      text(line, x, y + size, size, { bold, color, align });
      y += size + 3;
    }
  };
  const newPage = () => {
    page = [];
    pages.push(page);
    y = margin;
    let brandX = margin;
    if (logo) {
      const scale = Math.min(46 / logo.width, 42 / logo.height);
      page.push({ kind: 'logo', x: margin, y, w: logo.width * scale, h: logo.height * scale });
      brandX += 57;
    }
    paragraph(company.name, 15, { bold: true, color: ink, x: brandX, max: width - margin - brandX });
    for (const info of [company.address, company.contact, company.extra].filter(Boolean))
      paragraph(info, 9, { x: brandX, max: width - margin - brandX });
    y = Math.max(y, margin + 42) + 10;
    ruleAt(y, ink);
    y += 12;
    paragraph(doc.title, 14, { bold: true, color: ink, align: 'center', x: width / 2 });
    y += 6;
    pageBodyTop = y;
  };
  newPage();
  if (doc.details) paragraph(doc.details, 10);

  for (const section of doc.sections) {
    const header = section.columns || [];
    const count = header.length || section.rows[0]?.length || 1;
    const size = count > 9 ? 9 : 10;
    const weight = Array.from({ length: count }, (_, col) => {
      const samples = [header[col], ...section.rows.slice(0, 160).map((row) => row[col])];
      const widest = Math.max(0, ...samples.map((sample) => measure(size)(String(sample ?? '').slice(0, 140))));
      return Math.sqrt(Math.min(290, Math.max(34, widest)) + 20);
    });
    const weightSum = weight.reduce((a, b) => a + b, 0);
    const minimum = Math.min(52, contentWidth / count);
    const widths = weight.map((w) => minimum + (contentWidth - minimum * count) * w / weightSum);
    const cells = (values, bold) => widths.map((w, i) => wrap(values[i], w - pad * 2, measure(size, bold)));
    const headers = header.length ? cells(header, true) : [];
    const headerDepth = headers.length ? Math.max(...headers.map((cell) => cell.length)) : 0;
    const drawCells = (columns, first, depth, heading = false, bold = heading) => {
      const rowHeight = depth * lineHeight + pad * 2;
      if (heading) rect(margin, y, contentWidth, rowHeight, tint);
      let x = margin;
      widths.forEach((w, col) => {
        const numeric = section.numeric?.[col];
        columns[col].slice(first, first + depth).forEach((line, i) => {
          text(line, numeric ? x + w - pad : x + pad, y + pad + size + i * lineHeight, size,
            { bold, align: numeric ? 'right' : 'left' });
        });
        x += w;
      });
      y += rowHeight;
      ruleAt(y);
    };
    const heading = () => {
      y += 8;
      if (section.title) paragraph(section.title, 11, { bold: true, color: ink });
      if (headers.length) drawCells(headers, 0, headerDepth, true);
    };
    const headerSpace = 8 + (section.title ? wrap(section.title, contentWidth, measure(11, true)).length * 14 : 0)
      + (headerDepth ? headerDepth * lineHeight + pad * 2 : 0);
    if (y + headerSpace + lineHeight + pad * 2 > bottom) newPage();
    if (y + headerSpace + lineHeight + pad * 2 > bottom)
      throw new Error('The document heading is too large to fit on the selected paper.');
    heading();
    const rows = section.rows.map((row) => ({ row, bold: false }))
      .concat((section.totals || []).map((row) => ({ row, bold: true })));
    for (const { row, bold } of rows) {
      const columns = cells(row, bold);
      const depth = Math.max(...columns.map((cell) => cell.length));
      const capacity = () => Math.floor((bottom - y - pad * 2) / lineHeight);
      // Keep a normal row together. Split an unusually tall row across pages without dropping lines.
      const freshCapacity = Math.floor((bottom - pageBodyTop - headerSpace - pad * 2) / lineHeight);
      if (capacity() < depth && (capacity() < 1 || depth <= freshCapacity)) {
        newPage();
        heading();
      }
      for (let first = 0; first < depth;) {
        if (capacity() < 1) { newPage(); heading(); }
        const chunk = Math.min(depth - first, capacity());
        drawCells(columns, first, chunk, false, bold);
        first += chunk;
      }
    }
  }
  pages.forEach((commands, i) => {
    const label = `Page ${i + 1} of ${pages.length}`;
    commands.push({ kind: 'rect', x: margin, y: bottom + 8, w: contentWidth, h: .65, color: rule });
    commands.push({ kind: 'text', value: label, x: width / 2, y: height - margin + 3,
      size: 9, align: 'center', color: muted, width: measure(9)(label) });
  });
  return { pages, width, height, logo, paper };
}

export function documentPages(layout) {
  return html`<div class="document-sheets" data-paper="${layout.paper}">
    ${layout.pages.map((commands, i) => html`<svg class="document-sheet" role="img" aria-label="Page ${i + 1} of ${layout.pages.length}"
      viewBox="0 0 ${layout.width} ${layout.height}" width="${layout.width}pt" height="${layout.height}pt">
      <rect width="100%" height="100%" fill="white"></rect>
      ${commands.map((command) => {
        const { kind, x, y, w, h, color, value, size, bold, align } = command;
        if (kind === 'rect') return html`<rect x="${x}" y="${y}" width="${w}" height="${h}" fill="${color}"></rect>`;
        if (kind === 'logo') return html`<image x="${x}" y="${y}" width="${w}" height="${h}" href="${layout.logo.url}"></image>`;
        const anchor = align === 'center' ? 'middle' : align === 'right' ? 'end' : 'start';
        return html`<text x="${x}" y="${y}" font-family="${font}" font-size="${size}" font-weight="${bold ? 'bold' : 'normal'}"
          text-anchor="${anchor}" fill="${color}" xml:space="preserve">${value}</text>`;
      })}
    </svg>`)}
  </div>`;
}

export function paintDocumentPage(layout, commands, scale = 3) {
  const canvas = document.createElement('canvas');
  canvas.width = Math.ceil(layout.width * scale);
  canvas.height = Math.ceil(layout.height * scale);
  const ctx = canvas.getContext('2d', { alpha: false });
  ctx.scale(canvas.width / layout.width, canvas.height / layout.height);
  ctx.fillStyle = '#fff';
  ctx.fillRect(0, 0, layout.width, layout.height);
  for (const { kind, x, y, w, h, color, value, size, bold, align } of commands) {
    if (kind === 'logo') { ctx.drawImage(layout.logo.image, x, y, w, h); continue; }
    ctx.fillStyle = color;
    if (kind === 'rect') { ctx.fillRect(x, y, w, h); continue; }
    ctx.font = `${bold ? 'bold ' : ''}${size}px ${font}`;
    ctx.textAlign = align;
    ctx.fillText(value, x, y);
  }
  return canvas;
}
