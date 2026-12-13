#include "app/controls/chat_input.h"

#include "app/composer_format.h"
#include "app/theme.h"

#include <glib.h>
#include <map>
#include <md4c.h>
#include <numeric>
#include <ranges>

namespace app {
  namespace {
    constexpr std::string_view customMarker = "\uE000";
    constexpr std::size_t maximumQuoteIndent = 3;
    constexpr std::size_t multilineQuoteMarkerLength = 3;
    constexpr std::size_t customDelimiterLength = 2;
    struct PreviewParser {
      std::string_view input;
      std::vector<std::size_t> sourceOffsets;
      std::map<std::size_t, unsigned> markers;
      std::vector<unsigned> styles, scopes{ComposerPlain};
      unsigned custom = ComposerPlain;
      bool code = false;
      unsigned quoteDepth = 0;

      std::optional<std::size_t> offset(const char* text, std::size_t size) const {
        const auto address = reinterpret_cast<std::uintptr_t>(text);
        const auto start = reinterpret_cast<std::uintptr_t>(input.data());
        if (address < start || address - start > input.size() || size > input.size() - (address - start))
          return {};
        return address - start;
      }
      void paint(std::size_t begin, std::size_t end, unsigned ink) {
        std::fill(styles.begin() + sourceOffsets[begin], styles.begin() + sourceOffsets[end], ink);
      }
    };

    int enterBlock(MD_BLOCKTYPE type, void*, void* context) {
      auto& parser = *static_cast<PreviewParser*>(context);
      if (type == MD_BLOCK_CODE)
        parser.code = true;
      if (type == MD_BLOCK_QUOTE)
        ++parser.quoteDepth;
      return 0;
    }
    int leaveBlock(MD_BLOCKTYPE type, void*, void* context) {
      auto& parser = *static_cast<PreviewParser*>(context);
      if (type == MD_BLOCK_CODE)
        parser.code = false;
      if (type == MD_BLOCK_QUOTE)
        --parser.quoteDepth;
      return 0;
    }
    int enterSpan(MD_SPANTYPE type, void*, void* context) {
      auto& parser = *static_cast<PreviewParser*>(context);
      auto ink = parser.scopes.back();
      switch (type) {
      case MD_SPAN_STRONG:
        ink |= ComposerBold;
        break;
      case MD_SPAN_EM:
        ink |= ComposerItalic;
        break;
      case MD_SPAN_DEL:
        ink |= ComposerStrike;
        break;
      case MD_SPAN_CODE:
        ink = ComposerCode;
        break;
      case MD_SPAN_A:
        ink |= ComposerLink;
        break;
      default:
        break;
      }
      parser.scopes.push_back(ink);
      return 0;
    }
    int leaveSpan(MD_SPANTYPE, void*, void* context) {
      static_cast<PreviewParser*>(context)->scopes.pop_back();
      return 0;
    }
    int text(MD_TEXTTYPE type, const MD_CHAR* value, MD_SIZE size, void* context) {
      auto& parser = *static_cast<PreviewParser*>(context);
      const auto begin = parser.offset(value, size);
      if (!begin)
        return 0;
      const bool code = parser.code || type == MD_TEXT_CODE || (parser.scopes.back() & ComposerCode);
      auto at = *begin;
      while (at < *begin + size) {
        if (!code)
          if (const auto marker = parser.markers.find(at); marker != parser.markers.end()) {
            parser.paint(at, at + customMarker.size(), ComposerMarker);
            parser.custom ^= marker->second;
            at += customMarker.size();
            continue;
          }
        auto end = at + 1;
        while (end < *begin + size && (code || !parser.markers.contains(end)))
          ++end;
        parser.paint(
            at, end,
            (code ? ComposerCode : parser.scopes.back() | parser.custom)
                | (parser.quoteDepth ? ComposerQuote : ComposerPlain)
        );
        at = end;
      }
      return 0;
    }
    void parse(PreviewParser& state, bool indentedCode = false) {
      const MD_PARSER parser{
          .abi_version = 0,
          .flags = MD_FLAG_NOHTML | MD_FLAG_STRIKETHROUGH | (indentedCode ? 0U : MD_FLAG_NOINDENTEDCODEBLOCKS),
          .enter_block = enterBlock,
          .leave_block = leaveBlock,
          .enter_span = enterSpan,
          .leave_span = leaveSpan,
          .text = text
      };
      md_parse(state.input.data(), state.input.size(), &parser, &state);
    }
    PreviewParser plainParser(std::string_view source, bool indentedCode = false) {
      PreviewParser parser;
      parser.input = source;
      parser.styles.resize(source.size(), ComposerMarker);
      parser.sourceOffsets.resize(source.size() + 1);
      std::iota(parser.sourceOffsets.begin(), parser.sourceOffsets.end(), 0);
      parse(parser, indentedCode);
      return parser;
    }
    std::string escaped(std::string_view value) {
      auto* markup = g_markup_escape_text(value.data(), value.size());
      std::string result(markup);
      g_free(markup);
      return result;
    }
    void markMisspellings(
        std::string_view source, const SpellingResult& spelling, std::optional<SpellingResult::Range> activeWord,
        std::vector<unsigned>& styles, std::vector<SpellingResult::Range>& misspellings
    ) {
      const std::string_view checked = spelling.source;
      const bool draftChanged = source != checked;
      const auto prefix = static_cast<std::size_t>(std::ranges::mismatch(source, checked).in1 - source.begin());
      const auto remaining = source.substr(prefix);
      const auto suffix = static_cast<std::size_t>(
          std::ranges::mismatch(remaining | std::views::reverse, checked.substr(prefix) | std::views::reverse).in1
          - remaining.rbegin()
      );
      const auto wordCharacter = [](const char* at) {
        if (!at)
          return false;
        const auto ch = g_utf8_get_char(at);
        return g_unichar_isalnum(ch) || g_unichar_ismark(ch) || ch == '\'' || ch == U'’';
      };
      for (auto [begin, end] : spelling.mistakes) {
        if (draftChanged) {
          if (begin >= checked.size() - suffix) {
            begin = source.size() - (checked.size() - begin);
            end = source.size() - (checked.size() - end);
          } else if (end > prefix)
            continue;
          // The bytes survived, but typing next to them may have changed the word.
          if ((begin && wordCharacter(g_utf8_find_prev_char(source.data(), source.data() + begin)))
              || (end < source.size() && wordCharacter(source.data() + end)))
            continue;
        }
        if ((activeWord && activeWord->begin < end && begin < activeWord->end)
            || (styles[begin] & (ComposerMarker | ComposerLink | ComposerCode)))
          continue;
        misspellings.push_back({begin, end});
        for (auto i = begin; i < end; ++i)
          styles[i] |= ComposerMisspelled;
      }
    }
    std::string inkAttributes(unsigned ink) {
      std::string result;
      if (ink & ComposerBold)
        result += " weight=\"bold\"";
      if (ink & ComposerItalic)
        result += " style=\"italic\"";
      if (ink & ComposerMisspelled)
        result += " underline=\"error\" underline_color=\"" + formatRgbHex(theme::danger) + "\"";
      else if (ink & ComposerUnderline)
        result += " underline=\"single\"";
      if (ink & ComposerStrike)
        result += " strikethrough=\"true\"";
      if (ink & ComposerCode)
        result += " font_family=\"monospace\"";
      if (ink & ComposerMarker)
        result += " foreground=\"" + formatRgbHex(theme::muted) + "\"";
      else if (ink & ComposerLink)
        result += " foreground=\"" + formatRgbHex(theme::accent) + "\"";
      if (ink & (ComposerCode | ComposerSpoiler))
        result += " background=\"" + formatRgbHex(theme::raised) + "\"";
      return result;
    }
  } // namespace

  std::vector<unsigned> composerPreviewStyles(std::string_view source) {
    if (source.size() > maximumComposerBytes)
      return std::vector<unsigned>(source.size(), ComposerPlain);
    const auto literal = plainParser(source);
    std::vector<bool> tokenBytes(source.size());
    for (const auto& token : composerTokens(source))
      std::fill(tokenBytes.begin() + token.begin, tokenBytes.begin() + token.end, true);
    std::map<std::size_t, unsigned> pairs;
    for (const auto& [delimiter, ink] : {std::pair{"__", ComposerUnderline}, std::pair{"||", ComposerSpoiler}}) {
      std::optional<std::size_t> opening;
      for (std::size_t at = 0; at < source.size();) {
        if (source[at] == '\\') {
          at += std::min<std::size_t>(2, source.size() - at);
          continue;
        }
        if (!tokenBytes[at] && !(literal.styles[at] & ComposerCode) && source.substr(at).starts_with(delimiter)) {
          if (opening) {
            pairs[*opening] = ink;
            pairs[at] = ink;
            opening.reset();
          } else
            opening = at;
          at += std::string_view(delimiter).size();
        } else
          ++at;
      }
    }
    PreviewParser parser;
    std::string prepared;
    parser.styles.resize(source.size(), ComposerMarker);
    for (std::size_t at = 0; at < source.size();) {
      if (const auto marker = pairs.find(at); marker != pairs.end()) {
        parser.markers[prepared.size()] = marker->second;
        prepared += customMarker;
        parser.sourceOffsets.insert(parser.sourceOffsets.end(), customMarker.size(), at);
        at += customDelimiterLength;
      } else {
        parser.sourceOffsets.push_back(at);
        prepared += tokenBytes[at] ? 'x' : source[at];
        ++at;
      }
    }
    parser.sourceOffsets.push_back(source.size());
    parser.input = prepared;
    parse(parser);
    return parser.styles;
  }

  std::vector<TextReplacement> composerQuoteReplacements(std::string_view source) {
    std::vector<TextReplacement> result;
    if (source.empty() || source.size() > maximumComposerBytes || !source.contains('>'))
      return result;
    const auto parser = plainParser(source);
    bool multilineQuote = false;
    for (std::size_t at = 0; at < source.size();) {
      auto marker = at;
      while (marker < source.size() && source[marker] == ' ' && marker - at < maximumQuoteIndent)
        ++marker;
      if (!multilineQuote && source.substr(marker).starts_with(">>> ") && !(parser.styles[marker] & ComposerCode)) {
        result.push_back({marker, marker + multilineQuoteMarkerLength, "▎"});
        multilineQuote = true;
      }
      while (!multilineQuote
             && marker < source.size()
             && source[marker] == '>'
             && !(parser.styles[marker] & ComposerCode)) {
        const auto end = marker + 1;
        if (end < source.size() && source[end] != ' ' && source[end] != '\t' && source[end] != '\n')
          break;
        result.push_back({marker, end, "▎"});
        marker = end;
        while (marker < source.size() && (source[marker] == ' ' || source[marker] == '\t'))
          ++marker;
      }
      const auto next = source.find('\n', at);
      if (next == std::string_view::npos)
        break;
      if (multilineQuote)
        result.push_back({next, next + 1, "\n▎ "});
      at = next + 1;
    }
    return result;
  }

  std::string composerPreviewMarkup(
      std::string_view source, const TextPresentation& presentation, std::span<const unsigned> styles,
      std::size_t begin, std::size_t end
  ) {
    std::string result;
    for (std::size_t at = 0; at < source.size();) {
      const auto ink = at < styles.size() ? styles[at] : ComposerPlain;
      auto next = at + 1;
      if (const auto* token = presentation.replacementAt(at))
        next = token->end;
      else
        while (next < source.size() && next < styles.size() && styles[next] == ink && !presentation.replacementAt(next))
          ++next;
      const auto first = std::max(begin, presentation.displayOffset(at));
      const auto last = std::min(end, presentation.displayOffset(next));
      if (first < last) {
        const auto attributes = inkAttributes(ink);
        if (!attributes.empty())
          result += "<span" + attributes + ">";
        result += escaped(std::string_view(presentation.text()).substr(first, last - first));
        if (!attributes.empty())
          result += "</span>";
      }
      at = next;
    }
    return result;
  }
  std::string composerPreviewMarkup(std::string_view source, const TextPresentation& presentation) {
    return composerPreviewMarkup(source, presentation, composerPreviewStyles(source), 0, presentation.text().size());
  }
  ChatInput::ChatInput() {
    setTextPresenter(composerQuoteReplacements);
    setMarkupPresenter(
        [this](std::string_view source, const TextPresentation& presentation, std::size_t begin, std::size_t end) {
          if (source != m_styledSource || hasPreedit() != m_styledPreedit) {
            m_styledSource = source;
            m_styledPreedit = hasPreedit();
            m_styles = composerPreviewStyles(source);
            m_misspellings.clear();
            if (!m_styledPreedit && m_spelling)
              markMisspellings(source, *m_spelling, m_activeWord, m_styles, m_misspellings);
          }
          return composerPreviewMarkup(source, presentation, m_styles, begin, end);
        }
    );
  }

  std::optional<SpellingResult::Range> ChatInput::misspellingAt(std::size_t offset) const {
    for (const auto& range : m_misspellings)
      if (range.begin <= offset && offset < range.end)
        return range;
    return std::nullopt;
  }

  void ChatInput::setSpelling(
      std::shared_ptr<const SpellingResult> spelling, std::optional<SpellingResult::Range> activeWord
  ) {
    if (spelling && spelling->mistakes.empty())
      spelling.reset();
    if (m_spelling == spelling && (!spelling || m_activeWord == activeWord))
      return;
    m_activeWord = activeWord;
    m_spelling = std::move(spelling);
    m_styledSource.clear();
    refreshTextPresentation();
  }

  bool ChatInput::completeEmojiShortcodes(std::string_view inserted) {
    if (hasPreedit() || !inserted.contains(':'))
      return false;
    const auto state = textInputState();
    const auto begin = static_cast<std::size_t>(std::min(state.anchor, state.cursor));
    const auto end = static_cast<std::size_t>(std::max(state.anchor, state.cursor));
    auto text = value();
    text.replace(begin, end - begin, inserted);
    const auto caret = begin + inserted.size();
    if (text.size() > maximumComposerBytes || !g_utf8_validate(text.data(), text.size(), nullptr))
      return false;
    const auto styles = plainParser(text, true).styles;
    const auto tokens = composerTokens(text);
    std::size_t tokenIndex = 0, tokenEnd = 0;
    std::map<std::string, std::string> resolved;
    std::string converted;
    std::size_t copied = 0, convertedCaret = caret;
    std::size_t fence = 0;
    for (std::size_t at = 0; at < caret;) {
      while (tokenIndex < tokens.size() && tokens[tokenIndex].end <= at)
        tokenEnd = tokens[tokenIndex++].end;
      if (tokenIndex < tokens.size() && tokens[tokenIndex].begin <= at) {
        at = tokenEnd = tokens[tokenIndex++].end;
        continue;
      }
      if (text[at] == '\\') {
        at += std::min<std::size_t>(2, caret - at);
        continue;
      } else if (text[at] == '`') {
        auto next = at + 1;
        while (next < caret && text[next] == '`')
          ++next;
        if (!fence)
          fence = next - at;
        else if (fence == next - at)
          fence = 0;
        at = next;
        continue;
      }
      if (fence || text[at] != ':' || (styles[at] & (ComposerCode | ComposerLink | ComposerMarker))) {
        ++at;
        continue;
      }
      const auto closing = text.find(':', at + 1);
      if (closing == std::string::npos || closing >= caret)
        break;
      const auto name = std::string_view(text).substr(at + 1, closing - at - 1);
      if (name.empty() || !std::ranges::all_of(name, [](unsigned char ch) {
            return g_ascii_isalnum(ch) || ch == '_' || ch == '-' || ch == '+';
          })) {
        ++at;
        continue;
      }
      const auto start = at;
      at = closing + 1;
      if (closing < begin)
        continue;
      const auto wordStart = text.find_last_of(" \t\r\n", start);
      const auto wordBegin = std::max(tokenEnd, wordStart == std::string::npos ? 0 : wordStart + 1);
      const auto word = std::string_view(text).substr(wordBegin, at - wordBegin);
      if (word.contains("://")
          || word.contains('<')
          || word.contains("](")
          || word.starts_with("www.")
          || word.starts_with("mailto:"))
        continue;
      std::string alias(name);
      for (auto& ch : alias)
        ch = g_ascii_tolower(ch);
      auto [known, fresh] = resolved.try_emplace(alias);
      if (fresh)
        known->second = alias == "tm" ? std::string("\u2122\uFE0E")
            : m_emojiResolver         ? m_emojiResolver(alias)
                                      : std::string{};
      const auto& symbol = known->second;
      if (symbol.empty())
        continue;
      converted.append(text, copied, start - copied);
      converted += symbol;
      copied = at;
      convertedCaret -= at - start;
      convertedCaret += symbol.size();
    }
    if (!copied)
      return false;
    converted.append(text, copied, text.size() - copied);
    if (converted.size() > maximumComposerBytes)
      return false;
    return applyEdit(std::move(converted), convertedCaret, convertedCaret);
  }

  void ChatInput::textInputApplyEdit(const TextInputEdit& edit) {
    if (edit.hasCommitText
        && !edit.hasDelete
        && !edit.hasPreedit
        && !edit.submit
        && completeEmojiShortcodes(edit.commitText))
      return;
    Input::textInputApplyEdit(edit);
  }
} // namespace app
