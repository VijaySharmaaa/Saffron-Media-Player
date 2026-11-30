// Render each SVG in ./svg at the sizes given in its name list to transparent PNGs (Chromium via playwright-core).
const path = require('path');
const fs = require('fs');
const { chromium } = require(process.env.PLAYWRIGHT_CORE || 'playwright-core');   // npm install playwright-core, or point PLAYWRIGHT_CORE at an installed copy
(async () => {
  const jobs = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));   // [{svg, out, w, h}]
  const opts = { args: ['--disable-lcd-text'] };   // greyscale text: no ClearType colour fringes in the bitmaps
  let browser;
  try { browser = await chromium.launch(opts); } catch (e) { browser = await chromium.launch(Object.assign({ channel: 'chrome' }, opts)); }
  const page = await browser.newPage({ deviceScaleFactor: 1 });
  for (const j of jobs) {
    const svg = fs.readFileSync(j.svg, 'utf8');
    await page.setViewportSize({ width: j.w, height: j.h });
    await page.setContent(`<html><body style="margin:0;background:transparent"><div style="width:${j.w}px;height:${j.h}px">${svg.replace('<svg ', `<svg width="${j.w}" height="${j.h}" `)}</div></body></html>`);
    await page.screenshot({ path: j.out, omitBackground: true, clip: { x: 0, y: 0, width: j.w, height: j.h } });
  }
  await browser.close();
  console.log('rendered', jobs.length);
})().catch(e => { console.error(e); process.exit(1); });
