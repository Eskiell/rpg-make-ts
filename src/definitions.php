<?php

// Index the draft as text. Never include or evaluate a project section.
function utf16Length(string $text): int
{
    return strlen(mb_convert_encoding($text, 'UTF-16LE', 'UTF-8')) >> 1;
}

function codeTokens(string $source): array
{
    $prefix = str_starts_with(ltrim($source), '<?php') ? '' : '<?php ';
    $offset = -strlen($prefix);
    $tokens = [];
    $quote = null;
    foreach (PhpToken::tokenize($prefix . $source) as $token) {
        // QTextCursor positions count UTF-16 units. PHP offsets count bytes.
        $token->pos = $offset;
        $offset += utf16Length($token->text);
        if ($quote !== null) {
            if ($token->is($quote)) {
                $quote = null;
            }
        } elseif ($token->is(['"', '`', T_START_HEREDOC])) {
            $quote = $token->id === T_START_HEREDOC ? T_END_HEREDOC : $token->text;
            $tokens[] = $token;
        } elseif (!$token->isIgnorable() && !$token->is([T_INLINE_HTML, T_CLOSE_TAG])) {
            $tokens[] = $token;
        }
    }
    return $tokens;
}

const NAMES = [T_STRING, T_NAME_QUALIFIED, T_NAME_FULLY_QUALIFIED, T_NAME_RELATIVE];
const MEMBERS = ['->', '?->', '::'];

function keyName(string $name): string
{
    return strtolower(ltrim($name, '\\'));
}

final class Definitions
{
    private array $classes = [];
    private array $parents = [];
    private array $members = [];
    private array $functions = [];
    private array $methodsByName = [];
    private array $types = [];
    private array $assigned = [];
    private array $declared = [];
    private array $owners = [];
    private array $closing = [];
    private array $sources = [];

    public function add(int $section, string $source): void
    {
        $tokens = $this->sources[$section] = codeTokens($source);
        $stack = [];
        foreach ($tokens as $i => $token) {
            if ($token->text === '(') {
                $stack[] = $i;
            } elseif ($token->text === ')' && $stack) {
                $this->closing[$section][array_pop($stack)] = $i;
            }
        }

        $owner = '';
        $depth = 0;
        $classDepth = -1;
        $parametersEnd = -1;
        $propertyType = '';
        foreach ($tokens as $i => $token) {
            $prev = $tokens[$i - 1]->text ?? '';
            $next = $tokens[$i + 1] ?? null;
            if ($token->text === ';') {
                $propertyType = '';
            }
            // A property such as Main::$scene can receive several classes during a game.
            if ($next?->text === '=' && ($tokens[$i + 2]->id ?? 0) === T_NEW &&
                ($tokens[$i + 3]->id ?? 0) === T_STRING) {
                $base = $tokens[$i - 2]->text ?? '';
                if ($prev === '::' || ($prev === '->' && $base === '$this')) {
                    $class = $base === '$this' ? keyName($owner) : $this->resolve($base, keyName($owner));
                    $field = '$' . ltrim($token->text, '$');
                    $this->assigned[$class][$field][keyName($tokens[$i + 3]->text)] = true;
                }
            }
            if ($token->text === '{') {
                ++$depth;
            } elseif ($token->text === '}' && $depth > 0) {
                if ($depth === $classDepth) {
                    $owner = '';
                    $classDepth = -1;
                    $this->owners[$section][$i] = '';
                }
                --$depth;
            }
            if ($token->is([T_CLASS, T_INTERFACE, T_TRAIT, T_ENUM]) && $prev !== '::' && $next?->is(T_STRING)) {
                $owner = $next->text;
                $classDepth = $depth + 1;
                $this->owners[$section][$i] = $owner;
                $this->classes[keyName($owner)][] = $this->target($section, $i + 1, $owner);
                if (($tokens[$i + 2]->id ?? 0) === T_EXTENDS) {
                    $this->parents[keyName($owner)] = keyName($tokens[$i + 3]->text ?? '');
                }
            } elseif ($token->id === T_FUNCTION) {
                $j = $i + ($next?->text === '&' ? 2 : 1);
                $name = $tokens[$j]->text ?? '';
                if (!$name || $name === '(' || ($tokens[$j + 1]->text ?? '') !== '(') {
                    continue;
                }
                $parametersEnd = $this->closing[$section][$j + 1] ?? -1;
                $label = ($owner ? $owner . '::' : '') . $name . '()';
                $target = $this->target($section, $j, $label);
                $key = keyName($name);
                if ($owner) {
                    $this->members[keyName($owner)][$key][] = $target;
                    $this->methodsByName[$key][] = $target;
                } else {
                    $this->functions[$key][] = $target;
                }
                if ($parametersEnd > 0 && ($tokens[$parametersEnd + 1]->text ?? '') === ':') {
                    $r = $parametersEnd + 2;
                    if (($tokens[$r]->text ?? '') === '?') {
                        ++$r;
                    }
                    $this->types[$section][$j] = keyName($tokens[$r]->text ?? '');
                }
            } elseif ($owner && $depth === $classDepth && $token->id === T_VARIABLE &&
                      !in_array($prev, MEMBERS, true)) {
                // Constructor promotion also declares a property.
                $j = $i - 1;
                if ($i <= $parametersEnd && !in_array($tokens[$j]->id ?? 0, [T_PUBLIC, T_PROTECTED, T_PRIVATE], true)
                    && !in_array($tokens[$j - 1]->id ?? 0, [T_PUBLIC, T_PROTECTED, T_PRIVATE], true)) {
                    continue;
                }
                $target = $this->target($section, $i, $owner . '::' . $token->text);
                $this->members[keyName($owner)][$token->text][] = $target;
                if ($prev !== ',') {
                    $propertyType = keyName($prev);
                }
                $this->types[$section][$i] = $propertyType;
            }
        }
    }

    private function target(int $section, int $i, string $label): array
    {
        $token = $this->sources[$section][$i];
        $this->declared[$section][$i] = true;
        return [$section, $token->pos, utf16Length($token->text), $label, $i];
    }

    private function member(string $type, string $key): array
    {
        $seen = [];
        while ($type && !isset($seen[$type])) {
            if (isset($this->members[$type][$key])) {
                return $this->members[$type][$key];
            }
            $seen[$type] = true;
            $type = $this->parents[$type] ?? '';
        }
        return [];
    }

    private function resolve(string $name, string $owner): string
    {
        return match (keyName($name)) {
            'self', 'static' => $owner,
            'parent' => $this->parents[$owner] ?? '',
            default => keyName($name)
        };
    }

    public function links(): array
    {
        $links = [];
        foreach ($this->sources as $section => $tokens) {
            $owner = '';
            $locals = $expressions = [];
            $possible = [];
            $assignment = null;
            foreach ($tokens as $i => $token) {
                $owner = keyName($this->owners[$section][$i] ?? $owner);
                $name = $token->text;
                $prev = $tokens[$i - 1]->text ?? '';
                $next = $tokens[$i + 1]->text ?? '';
                if ($token->id === T_FUNCTION) {
                    $locals = [];
                    $assignment = null;
                }
                if ($name === ';' && $assignment !== null) {
                    $locals[$assignment] = $expressions[$i - 1] ?? '';
                    $assignment = null;
                }
                $targets = [];
                $type = '';
                $member = in_array($prev, MEMBERS, true);
                if ($member) {
                    $receiver = $expressions[$i - 2] ?? '';
                    $key = $next === '(' ? keyName($name) : '$' . ltrim($name, '$');
                    $targets = $this->member($receiver, $key);
                    if (!$targets && isset($possible[$i - 2])) {
                        foreach ($possible[$i - 2] as $candidate) {
                            foreach ($this->member($candidate, $key) as $target) {
                                $targets[$target[0] . ':' . $target[1]] = $target;
                            }
                        }
                        $targets = array_values($targets);
                    }
                    if (isset($this->assigned[$receiver][$key])) {
                        $possible[$i] = array_keys($this->assigned[$receiver][$key]);
                    }
                    if (!$targets && $prev !== '::' && !isset($this->classes[$receiver]) && $next === '(') {
                        $targets = $this->methodsByName[$key] ?? [];
                    }
                } elseif ($token->id === T_VARIABLE) {
                    if ($next === '=') {
                        $assignment = $name;
                    }
                    if (isset($tokens[$i - 1]) && $tokens[$i - 1]->is(NAMES)) {
                        $locals[$name] = $this->resolve($prev, $owner);
                    }
                    $type = $name === '$this' ? $owner : ($locals[$name] ?? '');
                } elseif ($token->is(NAMES) || ($token->id === T_STATIC && $next === '::')) {
                    $type = $this->resolve($name, $owner);
                    if ($next === '(' && ($tokens[$i - 1]->id ?? 0) !== T_NEW) {
                        $targets = $this->functions[keyName($name)] ?? [];
                        $type = '';
                    } else {
                        $targets = $this->classes[$type] ?? [];
                    }
                } else {
                    continue;
                }

                if ($targets && !isset($this->declared[$section][$i])) {
                    $links[] = [$section, $token->pos, utf16Length($name), $targets];
                    if (count($targets) === 1) {
                        [$s, , , , $j] = $targets[0];
                        if (isset($this->types[$s][$j])) {
                            $type = $this->resolve($this->types[$s][$j], $expressions[$i - 2] ?? '');
                        }
                    }
                }
                // A method's return type belongs to its closing parenthesis in a chained call.
                $end = $next === '(' ? ($this->closing[$section][$i + 1] ?? $i) : $i;
                $expressions[$end] = $type;
            }
        }
        return $links;
    }
}

$index = new Definitions();
foreach (json_decode(stream_get_contents(STDIN), true, 512, JSON_THROW_ON_ERROR) as $i => $source) {
    $index->add($i, $source);
}
echo json_encode($index->links(), JSON_THROW_ON_ERROR);
