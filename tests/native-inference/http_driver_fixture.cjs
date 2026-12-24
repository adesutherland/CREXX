'use strict'
// Loopback conformance fixture for the four public HTTP adapters. Never use a
// live API key or forward a request outside this ephemeral local listener.
const assert = require('node:assert/strict')
const http = require('node:http')
const { spawn } = require('node:child_process')
const { once } = require('node:events')

function response(request, body) {
    assert.equal(request.method, 'POST')
    const text = 'Hello 🌍'
    let prompt, payload
    if (request.url === '/v1beta/models/test-model:generateContent') {
        assert.equal(request.headers['x-goog-api-key'], 'fixture-key')
        prompt = body.contents[0].parts[0].text
        payload = { candidates: [{ content: { parts: [{ text }] } }] }
    } else {
        assert.equal(body.model, 'test-model')
        if (request.url === '/api/generate') {
            prompt = body.prompt
            payload = { response: text, done: true }
        } else if (request.url === '/v1/responses') {
            assert.equal(request.headers.authorization, 'Bearer fixture-key')
            prompt = body.input
            payload = { output: [{ content: [{ type: 'output_text', text }] }] }
        } else {
            assert.equal(request.url, '/v1/messages')
            assert.equal(request.headers['x-api-key'], 'fixture-key')
            prompt = body.messages[0].content
            payload = { content: [{ type: 'text', text }] }
        }
    }
    assert.equal(typeof prompt, 'string')
    if (prompt === 'http-error') return [503, JSON.stringify({ error: { message: 'fixture unavailable' } })]
    return [200, prompt === 'bad-json' ? 'not json' : JSON.stringify(payload)]
}

async function main() {
    const failures = [], visited = new Set()
    const server = http.createServer({requestTimeout: 0, headersTimeout: 0}, async (req, res) => {
        let status, data
        try {
            const chunks = []
            for await (const part of req) chunks.push(part)
            const body = Buffer.concat(chunks)
            assert.equal(body.length, Number(req.headers['content-length']))
            ;[status, data] = response(req, JSON.parse(body))
            visited.add(req.url)
        } catch (error) {
            failures.push(error)
            status = 500
            data = 'fixture contract failed'
        }
        res.writeHead(status, { 'Content-Type': 'application/json', 'Content-Length': Buffer.byteLength(data), Connection: 'close' })
        res.end(data)
    })
    server.listen(0, '127.0.0.1')
    await once(server, 'listening')
    try {
        const child = spawn(process.argv[2], [...process.argv.slice(3), '-a', String(server.address().port)], { stdio: 'inherit' })
        const [code, signal] = await once(child, 'close')
        if (failures.length) throw new AggregateError(failures, 'HTTP fixture contract')
        assert.equal(code, 0, 'HTTP driver failed: ' + (signal || code))
        assert.equal(visited.size, 4, 'Some HTTP drivers did not run')
    } finally {
        server.close()
    }
}
main().catch(error => { console.error('FAIL: HTTP fixture', error); process.exitCode = 1 })
