<?php
// One CLI process runs a single playtest. Keep ordinary script output off the protocol stream.
ob_start(static fn(string $text): string => '', 4096);
set_error_handler(static function (int $level, string $message, string $file, int $line): bool {
    if (!(error_reporting() & $level)) {
        return false;
    }
    throw new ErrorException($message, 0, $level, $file, $line);
});

function sendReply(array $result): void
{
    $bytes = json_encode($result, JSON_THROW_ON_ERROR | JSON_INVALID_UTF8_SUBSTITUTE);
    fwrite(STDOUT, $bytes . "\n");
}

function reportFailure(string $message, string $file, int $line, string $origin = ''): void
{
    $index = preg_match('~section_(-?\d+)\.php$~', $file, $matches) ? (int)$matches[1] : -1;
    sendReply(['error' => substr($message, 0, 4096), 'index' => $index, 'line' => $line, 'origin' => $origin]);
}

register_shutdown_function(static function (): void {
    $error = error_get_last();
    if ($error && ($error['type'] & (E_ERROR | E_PARSE | E_COMPILE_ERROR | E_USER_ERROR))) {
        reportFailure($error['message'], $error['file'], $error['line']);
    }
});

function drawList(mixed $commands): array
{
    if ($commands === null) {
        return ['finished' => true];
    }
    if (!is_array($commands) || !array_is_list($commands) || count($commands) > 8192) {
        throw new UnexpectedValueException('Main::frame must return up to 8192 draw commands or null.');
    }
    $bytes = 0;
    foreach ($commands as $row) {
        if (!is_array($row) || !array_is_list($row) || !isset($row[0]) || count($row) > 16) {
            throw new UnexpectedValueException('Invalid draw command.');
        }
        foreach ($row as $value) {
            if (is_string($value)) {
                $bytes += strlen($value);
                if (strlen($value) > 4096 || $bytes > 1048576) {
                    throw new LengthException('Too much text in one frame.');
                }
            } elseif (!is_int($value) && !is_float($value)) {
                throw new UnexpectedValueException('Draw arguments must be numbers or strings.');
            }
        }
    }
    return ['draws' => $commands];
}

while (($_rpgLine = fgets(STDIN)) !== false) {
    try {
        $_rpgRequest = json_decode($_rpgLine, true, 512, JSON_THROW_ON_ERROR);
        unset($_rpgLine);
        if (isset($_rpgRequest['project'])) {
            $data_project = $_rpgRequest['project'];
            sendReply(['ok' => true]);
        } elseif (isset($_rpgRequest['index'])) {
            require __DIR__ . '/section_' . (int)$_rpgRequest['index'] . '.php';
            sendReply(['ok' => true]);
        } else {
            sendReply(drawList(Main::frame($_rpgRequest['pressed'], $_rpgRequest['held'])));
        }
    } catch (Throwable $_rpgError) {
        $_rpgOrigin = '';
        if (str_contains($_rpgError->getFile(), "eval()'d code")) {
            $_rpgOrigin = 'Event script';
            if (isset(Main::$interpreter->eventId)) {
                $_rpgOrigin .= ' ' . Main::$interpreter->eventId;
            }
        }
        reportFailure(get_class($_rpgError) . ': ' . $_rpgError->getMessage(),
            $_rpgError->getFile(), $_rpgError->getLine(), $_rpgOrigin);
    }
}
