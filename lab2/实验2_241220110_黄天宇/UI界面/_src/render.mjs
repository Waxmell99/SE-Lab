// 用 Playwright Chromium 把 HTML 初稿导出为 PNG
// 运行：node render.mjs
import { createRequire } from 'module';
import { fileURLToPath, pathToFileURL } from 'url';
import { dirname, resolve } from 'path';

const require = createRequire('/tmp/ui-tools/');
const { chromium } = require('playwright');

const here = dirname(fileURLToPath(import.meta.url));
const outDir = resolve(here, '..');

const mobile = [
  ['s1-login', '界面1_登录注册.png'],
  ['s2-home', '界面2_首页检索.png'],
  ['s3-detail', '界面3_商品详情.png'],
  ['s4-publish', '界面4_发布商品.png'],
  ['s13-edit', '界面13_商品编辑与改价.png'],
  ['s5-myres', '界面5_我的预约.png'],
  ['s6-seller', '界面6_卖家预约管理.png'],
  ['s12-msg', '界面12_消息中心.png'],
];
const admin = [
  ['s7-audit', '界面7_管理员_商品审核.png'],
  ['s8-report', '界面8_管理员_举报处理.png'],
  ['s9-stats', '界面9_管理员_日志统计.png'],
  ['s10-system', '界面10_管理员_分类与系统.png'],
  ['s11-appeal', '界面11_管理员_处罚与申诉.png'],
];

const browser = await chromium.launch();

async function shoot(file, width, height, items) {
  const page = await browser.newPage({
    viewport: { width, height },
    deviceScaleFactor: 2,
  });
  await page.goto(pathToFileURL(resolve(here, file)).href, { waitUntil: 'networkidle' });
  await page.evaluate(() => document.fonts.ready);
  await page.waitForTimeout(300);
  for (const [id, name] of items) {
    const el = page.locator('#' + id);
    await el.scrollIntoViewIfNeeded();
    await el.screenshot({ path: resolve(outDir, name) });
    console.log('✓', name);
  }
  await page.close();
}

await shoot('mobile.html', 3500, 960, mobile);
await shoot('admin.html', 1540, 4800, admin);

await browser.close();