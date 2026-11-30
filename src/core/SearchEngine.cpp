#include "core/SearchEngine.h"
#include "core/Tokenizer.h"
#include "engine/parser/HtmlParser.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

bool SearchEngine::load(const std::string& corpusFolder) {
    corpusFolder_ = corpusFolder;
    loaded_ = buildFromFolder(corpusFolder, trie_, index_, docs_, graph_, pathToDoc_, stats_);
    return loaded_;
}

SearchResponse SearchEngine::search(const std::string& rawQuery, int k) const {
    SearchResponse response;
    if (!loaded_) return response;

    auto start = std::chrono::steady_clock::now();

    QueryProcessor qp(trie_, index_, stats_.numDocs);
    QueryResult qRes = qp.evaluate(rawQuery);
    response.postfixTrace = qRes.postfixTrace;

    Ranker ranker(trie_, index_, docs_, stats_);
    ranker.setWeights(weights_);
    response.results = ranker.rank(qRes.candidates, qRes.positiveWords, k);

    auto end = std::chrono::steady_clock::now();
    response.elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
    return response;
}

bool SearchEngine::explain(DocId doc, const std::string& rawQuery, ScoreBreakdown& out) const {
    if (!loaded_ || doc < 0 || doc >= static_cast<int>(docs_.size())) {
        return false;
    }

    QueryProcessor qp(trie_, index_, stats_.numDocs);
    QueryResult qRes = qp.evaluate(rawQuery);

    Ranker ranker(trie_, index_, docs_, stats_);
    ranker.setWeights(weights_);
    return ranker.explain(doc, qRes.positiveWords, out);
}

const DocInfo& SearchEngine::getDocInfo(DocId doc) const {
    static const DocInfo EMPTY_DOC;
    if (doc < 0 || doc >= static_cast<int>(docs_.size())) {
        return EMPTY_DOC;
    }
    return docs_[doc];
}

std::string SearchEngine::generateSnippet(DocId doc, const std::string& rawQuery) const {
    if (!loaded_ || doc < 0 || doc >= static_cast<int>(docs_.size())) {
        return "";
    }

    fs::path fullPath = docs_[doc].path;
    std::string html;
    if (!readFile(fullPath.string(), html)) {
        return "(Unable to load preview snippet)";
    }

    ParsedDocument pd = parseHtml(html);
    if (pd.tokens.empty()) {
        return "(No preview text available)";
    }

    QueryProcessor qp(trie_, index_, stats_.numDocs);
    QueryResult qRes = qp.evaluate(rawQuery);

    // Find first token matching any positive query word
    size_t matchIdx = 0;
    for (size_t i = 0; i < pd.tokens.size(); i++) {
        for (const std::string& qw : qRes.positiveWords) {
            if (pd.tokens[i].word == qw) {
                matchIdx = i;
                goto found_match;
            }
        }
    }

found_match:
    size_t windowStart = (matchIdx > 10) ? (matchIdx - 10) : 0;
    size_t windowEnd = std::min(pd.tokens.size(), windowStart + 24);

    std::ostringstream oss;
    if (windowStart > 0) oss << "...";
    for (size_t i = windowStart; i < windowEnd; i++) {
        if (i > windowStart) oss << ' ';
        bool isMatch = false;
        for (const std::string& qw : qRes.positiveWords) {
            if (pd.tokens[i].word == qw) {
                isMatch = true;
                break;
            }
        }
        if (isMatch) {
            oss << "**" << pd.tokens[i].word << "**";
        } else {
            oss << pd.tokens[i].word;
        }
    }
    if (windowEnd < pd.tokens.size()) oss << "...";
    return oss.str();
}