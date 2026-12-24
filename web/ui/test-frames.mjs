// The hosted relay uses LF-delimited UTF-8 frames. An unterminated fragment
// is a broken stream, even when its bytes happen to form valid JSON.
async function* frames(stdout) {
  let pending = '';
  for await (const chunk of stdout.setEncoding('utf8')) {
    pending += chunk;
    let start = 0, end;
    while ((end = pending.indexOf('\n', start)) !== -1) {
      yield pending.slice(start, end);
      start = end + 1;
    }
    pending = pending.slice(start);
  }
  if (pending.length) throw new Error('Unterminated UI owner frame');
}

export function observeOwner(child) {
  const lines = frames(child.stdout);
  let error, stderr = '';
  child.stderr.setEncoding('utf8').on('data', data => { stderr += data; });
  child.on('error', cause => { error = cause; });
  // Subscribe before reading the first frame so a fast exit cannot race us.
  const closed = new Promise(resolve => child.once('close', (code, signal) => resolve({code, signal})));
  async function next() {
    const {value, done} = await lines.next();
    if (error) throw error;
    if (done) throw new Error('UI owner closed before the expected frame. ' + stderr);
    return JSON.parse(value);
  }
  async function checkExit() {
    // Drain before waiting for close. Extra output can fill a pipe and
    // prevent the producer from ever reaching its exit.
    let trailing = false;
    for await (const line of lines) trailing = true;
    const {code, signal} = await closed;
    if (error) throw error;
    if (code !== 0) throw new Error('UI owner exited with ' + (signal || code) + '. ' + stderr);
    if (trailing) throw new Error('Unexpected output after the final UI owner frame');
  }
  return {next, checkExit};
}
