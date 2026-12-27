const {chromium}=require('../.tools/browser-tests/node_modules/playwright-core');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');

async function main(){
    const browser=await chromium.launch({
        executablePath:process.env.CHROME_PATH||'/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
        headless:true
    });
    try {
        const page=await browser.newPage({offline:true,viewport:{width:920,height:890}});
        const errors=[];
        page.on('pageerror',err=>errors.push(err.message));
        await page.goto(pathToFileURL('.build/habits.html').href);
        assert.equal(await page.locator('#grid i').count(),64);
        await page.screenshot({path:'.build/habits.png',fullPage:true});
        for(const width of [360,920]){
            await page.setViewportSize({width,height:890});
            for(const button of await page.locator('button').all()){
                await button.click();
                for(const choice of ['first','second']){
                    await page.selectOption('#round',choice);
                    await page.selectOption('#letter',choice==='first'?'ㅏ':'ㅎ');
                    assert.match(await page.textContent('#pace'),choice==='first'?/표본 5개/:/표본 10개/);
                    assert.equal(await page.locator('#grid i').count(),64);
                    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
                }
            }
        }
        assert.deepEqual(errors,[]);
        console.log('PASS  offline habits report, profile and jamo selection, rounds, mobile');
    } finally {await browser.close()}
}
main().catch(e=>{console.error(e);process.exitCode=1});
