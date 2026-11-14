import { HighlightStyle, StreamLanguage, syntaxHighlighting } from '@codemirror/language'
import { tags } from '@lezer/highlight'

const KEYWORDS = new Set(['let', 'param', 'fn', 'export', 'if', 'else', 'for', 'in', 'true', 'false'])

/** A token-level description of the language: enough for colouring, not for checking. */
const caliper = StreamLanguage.define({
  token(stream) {
    if (stream.eatSpace()) return null
    if (stream.match('//')) {
      stream.skipToEnd()
      return 'comment'
    }
    if (stream.match(/^\d+(\.\d+)?[A-Za-z_]*/)) return 'number'
    if (stream.match(/^[A-Za-z_]\w*/)) {
      const word = stream.current()
      if (KEYWORDS.has(word)) return 'keyword'
      if (/^[A-Z]/.test(word)) return 'typeName'
      if (stream.peek() === '(') return 'variableName.function'
      if (stream.peek() === ':') return 'propertyName'
      return 'variableName'
    }
    stream.next()
    return 'operator'
  },
})

const highlighting = HighlightStyle.define([
  { tag: tags.comment, color: 'var(--syntax-comment)', fontStyle: 'italic' },
  { tag: tags.keyword, color: 'var(--syntax-keyword)' },
  { tag: tags.number, color: 'var(--syntax-number)' },
  { tag: tags.typeName, color: 'var(--syntax-type)' },
  { tag: tags.function(tags.variableName), color: 'var(--syntax-function)' },
  { tag: tags.propertyName, color: 'var(--syntax-property)' },
])

export const caliperLanguage = [caliper, syntaxHighlighting(highlighting)]
