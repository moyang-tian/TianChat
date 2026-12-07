const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

test('verification email uses the configured sender without contacting external services', async () => {
    let sent;
    const config = { email_user: 'tian@example.com' };
    class Server {
        addService() {}
        bindAsync(_address, _credentials, callback) { callback(); }
    }
    const modules = {
        './logger': { info() {}, debug() {}, error() {} },
        '@grpc/grpc-js': { Server, ServerCredentials: { createInsecure() { return {}; } } },
        './proto': { VarifyService: { service: {} } },
        './const': { code_prefix: 'code_', Errors: { Success: 0, Exception: 2 } },
        uuid: { v4() { throw new Error('Cached fixture must not generate a new code'); } },
        './email': { async SendMail(options) { sent = options; return 'accepted'; } },
        './redis': { async GetRedis() { return '1234'; } },
        './config': config,
    };
    const context = vm.createContext({ require(name) {
        assert.ok(Object.hasOwn(modules, name), `Unexpected dependency: ${name}`);
        return modules[name];
    } });
    const sourcePath = path.join(__dirname, '../../VarifyServer/server.js');
    vm.runInContext(fs.readFileSync(sourcePath, 'utf8'), context, { filename: sourcePath });
    let reply;
    await context.GetVarifyCode({ request: { email: 'recipient@example.com' } },
        (error, value) => { assert.equal(error, null); reply = value; });
    assert.ok(sent, 'Handler must send the verification email through its transport');
    assert.equal(sent.from, config.email_user);
    assert.equal(sent.to, 'recipient@example.com');
    assert.equal(reply.error, 0);
});
