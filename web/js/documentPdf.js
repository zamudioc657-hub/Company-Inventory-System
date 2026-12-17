import { paintDocumentPage } from './documents.js';

const encoder = new TextEncoder();
const utf16Hex = (value) => {
  let hex = 'FEFF';
  for (let i = 0; i < value.length; i++) hex += value.charCodeAt(i).toString(16).padStart(4, '0');
  return hex;
};

// Paint the same document that is shown in the preview. Invisible text with ActualText
// retains searchable Unicode even when the system font uses a fallback glyph.
export async function documentPdf(layout) {
  const chunks = [];
  const offsets = [0];
  let position = 0;
  const push = (value) => {
    const bytes = typeof value === 'string' ? encoder.encode(value) : value;
    chunks.push(bytes);
    position += bytes.byteLength;
  };
  const object = (body) => {
    const id = offsets.length;
    offsets.push(position);
    push(`${id} 0 obj\n`);
    for (const part of body) push(part);
    push('\nendobj\n');
    return id;
  };
  const stream = (bytes, attributes = '') => {
    const buffer = typeof bytes === 'string' ? encoder.encode(bytes) : bytes;
    return object([`<< /Length ${buffer.byteLength} ${attributes} >>\nstream\n`, buffer, '\nendstream']);
  };
  const { width, height, pages } = layout;
  push('%PDF-1.4\n%PDF document\n');
  object(['<< /Type /Catalog /Pages 2 0 R >>']);
  const kids = pages.map((_, i) => `${6 + i * 3} 0 R`).join(' ');
  object([`<< /Type /Pages /Count ${pages.length} /Kids [${kids}] >>`]);
  object(['<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>']);
  for (const commands of pages) {
    const canvas = paintDocumentPage(layout, commands);
    const jpeg = await new Promise((resolve) => canvas.toBlob(resolve, 'image/jpeg', .95));
    if (!jpeg) throw new Error('The PDF page could not be prepared.');
    const image = stream(await jpeg.arrayBuffer(), `/Type /XObject /Subtype /Image /Width ${canvas.width} /Height ${canvas.height} /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /DCTDecode`);
    canvas.width = canvas.height = 1;
    const text = commands.filter((command) => command.kind === 'text' && command.value).map((line) => {
      const x = line.x - (line.align === 'right' ? line.width : line.align === 'center' ? line.width / 2 : 0);
      const y = height - line.y;
      const placeholder = 'x'.repeat(line.value.length);
      const scale = line.width ? 200 * line.width / (line.size * placeholder.length) : 100;
      return `/Span << /ActualText <${utf16Hex(line.value)}> >> BDC /F1 ${line.size} Tf ${scale.toFixed(2)} Tz 1 0 0 1 ${x.toFixed(2)} ${y.toFixed(2)} Tm (${placeholder}) Tj EMC\n`;
    }).join('');
    const content = stream(`q ${width} 0 0 ${height} 0 0 cm /Pg Do Q\nBT 3 Tr\n${text}ET`);
    object([`<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ${width} ${height}] /Resources << /XObject << /Pg ${image} 0 R >> /Font << /F1 3 0 R >> >> /Contents ${content} 0 R >>`]);
  }
  const start = position;
  push(`xref\n0 ${offsets.length}\n0000000000 65535 f \n`);
  for (const offset of offsets.slice(1)) push(`${String(offset).padStart(10, '0')} 00000 n \n`);
  push(`trailer\n<< /Size ${offsets.length} /Root 1 0 R >>\nstartxref\n${start}\n%%EOF\n`);
  return new Blob(chunks, { type: 'application/pdf' });
}
