import assert from 'node:assert/strict';

export async function runComponentPreviewCells(client, open, wait, dispose) {
  for (const [id, text] of [
    ['LokaPreview_Tutorial_Step3Node', 'Toggle details'],
    ['LokaPreview_MineSweeper_MineCell', '.'],
  ]) {
    await open(id);
    const button = "document.querySelector('button')";
    assert.equal(await client.evaluate(button + '.innerText'), text);
    assert.ok(await client.evaluate(button + '.checkVisibility()'));
    if (text === '.') {
      await client.evaluate(button + '.click()');
      await wait(button + '.innerText', '2');
    }
    await dispose();
    await wait("messages.some(m=>m.type==='completed')");
    assert.deepEqual(client.errors, []);
    console.log(id + ': component preview passed');
  }
}
