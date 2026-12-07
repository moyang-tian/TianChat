const fs = require('fs');
const path = require('path');

const rootDirectory = process.env.TIANCHAT_LOG_DIRECTORY || 'logs';
const serviceName = process.env.TIANCHAT_LOG_SERVICE || 'varifyserver';

function formatTimestamp() {
    const now = new Date();
    const pad = (value, width = 2) => String(value).padStart(width, '0');
    return `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())}`
        + ` ${pad(now.getHours())}:${pad(now.getMinutes())}:${pad(now.getSeconds())}.`
        + `${pad(now.getMilliseconds(), 3)}`;
}

function serialize(value) {
    if (value instanceof Error) {
        return value.stack || value.message;
    }
    if (typeof value === 'string') {
        return value;
    }
    try {
        return JSON.stringify(value);
    } catch (error) {
        return String(value);
    }
}

function write(level, values) {
    const date = new Date().toISOString().slice(0, 10);
    const directory = path.join(rootDirectory, serviceName, date);
    const filePath = path.join(directory, `${serviceName}.log`);
    const line = `[${formatTimestamp()}] [${level}] ${values.map(serialize).join(' ')}\n`;

    try {
        fs.mkdirSync(directory, { recursive: true });
        fs.appendFileSync(filePath, line, { encoding: 'utf8' });
    } catch (error) {
        // 日志自身写入失败时不能再次调用 Logger，直接保留控制台降级路径。
        console.error('[Logger] write failed:', error);
        return false;
    }

    if (level === 'DEBUG' && process.env.NODE_ENV !== 'production') {
        process.stdout.write(line);
    }
    if (level === 'ERROR' || level === 'FATAL') {
        process.stderr.write(line);
    }
    return true;
}

module.exports = {
    debug: (...values) => write('DEBUG', values),
    info: (...values) => write('INFO', values),
    warning: (...values) => write('WARNING', values),
    error: (...values) => write('ERROR', values),
    fatal: (...values) => write('FATAL', values),
};
