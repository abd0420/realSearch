#include "core/QueryProcessor.h"
#include "core/Tokenizer.h"
#include <cctype>
#include <sstream>

QueryProcessor::QueryProcessor(const Trie& trie, const InvertedIndex& index, int totalDocs)
    : trie_(trie), index_(index), totalDocs_(totalDocs) {}

bool QueryProcessor::isStopWord(const std::string& word) {
    static const char* STOP_WORDS[] = {
        "a", "an", "and", "are", "as", "at", "be", "by", "for", "from",
        "has", "have", "how", "in", "is", "it", "of", "on", "or", "that",
        "the", "this", "to", "was", "were", "what", "when", "where", "which",
        "who", "why", "will", "with"
    };
    for (const char* sw : STOP_WORDS) {
        if (word == sw) return true;
    }
    return false;
}

int QueryProcessor::precedence(QueryTokenType type) {
    switch (type) {
        case QueryTokenType::NOT: return 3;
        case QueryTokenType::AND: return 2;
        case QueryTokenType::OR:  return 1;
        default:                  return 0;
    }
}

bool QueryProcessor::isOperand(QueryTokenType type) {
    return type == QueryTokenType::TERM ||
           type == QueryTokenType::PHRASE ||
           type == QueryTokenType::RPAREN;
}

std::vector<QueryToken> QueryProcessor::tokenize(const std::string& rawQuery) const {
    std::vector<QueryToken> rawTokens;
    size_t i = 0;
    const size_t n = rawQuery.size();

    while (i < n) {
        if (std::isspace(static_cast<unsigned char>(rawQuery[i]))) {
            i++;
            continue;
        }

        if (rawQuery[i] == '(') {
            rawTokens.push_back({QueryTokenType::LPAREN, "("});
            i++;
        } else if (rawQuery[i] == ')') {
            rawTokens.push_back({QueryTokenType::RPAREN, ")"});
            i++;
        } else if (rawQuery[i] == '"') {
            i++; // skip opening quote
            size_t start = i;
            while (i < n && rawQuery[i] != '"') {
                i++;
            }
            std::string phraseContent = rawQuery.substr(start, i - start);
            if (i < n && rawQuery[i] == '"') {
                i++; // skip closing quote
            }
            std::vector<std::string> words = ::tokenize(phraseContent);
            if (!words.empty()) {
                std::string joined;
                for (size_t w = 0; w < words.size(); w++) {
                    if (w > 0) joined += " ";
                    joined += words[w];
                }
                rawTokens.push_back({QueryTokenType::PHRASE, joined});
            }
        } else {
            size_t start = i;
            while (i < n &&
                   !std::isspace(static_cast<unsigned char>(rawQuery[i])) &&
                   rawQuery[i] != '(' &&
                   rawQuery[i] != ')' &&
                   rawQuery[i] != '"') {
                i++;
            }
            std::string chunk = rawQuery.substr(start, i - start);

            if (chunk == "AND") {
                rawTokens.push_back({QueryTokenType::AND, "AND"});
            } else if (chunk == "OR") {
                rawTokens.push_back({QueryTokenType::OR, "OR"});
            } else if (chunk == "NOT") {
                rawTokens.push_back({QueryTokenType::NOT, "NOT"});
            } else {
                std::vector<std::string> subWords = ::tokenize(chunk);
                for (const std::string& w : subWords) {
                    if (!isStopWord(w)) {
                        rawTokens.push_back({QueryTokenType::TERM, w});
                    }
                }
            }
        }
    }

    // Insert implicit AND where two operands (or operand and '(' / 'NOT') meet
    std::vector<QueryToken> result;
    for (size_t k = 0; k < rawTokens.size(); k++) {
        if (k > 0) {
            QueryTokenType prev = rawTokens[k - 1].type;
            QueryTokenType curr = rawTokens[k].type;
            bool prevEndsOperand = isOperand(prev);
            bool currStartsOperand = (curr == QueryTokenType::TERM ||
                                      curr == QueryTokenType::PHRASE ||
                                      curr == QueryTokenType::LPAREN ||
                                      curr == QueryTokenType::NOT);
            if (prevEndsOperand && currStartsOperand) {
                result.push_back({QueryTokenType::AND, "AND"});
            }
        }
        result.push_back(rawTokens[k]);
    }

    return result;
}

std::vector<QueryToken> QueryProcessor::toPostfix(const std::vector<QueryToken>& infixTokens) const {
    std::vector<QueryToken> output;
    Stack<QueryToken> opStack;

    for (const QueryToken& tok : infixTokens) {
        if (tok.type == QueryTokenType::TERM || tok.type == QueryTokenType::PHRASE) {
            output.push_back(tok);
        } else if (tok.type == QueryTokenType::LPAREN) {
            opStack.push(tok);
        } else if (tok.type == QueryTokenType::RPAREN) {
            while (!opStack.isEmpty() && opStack.getTop().type != QueryTokenType::LPAREN) {
                output.push_back(opStack.getTop());
                opStack.pop();
            }
            if (!opStack.isEmpty() && opStack.getTop().type == QueryTokenType::LPAREN) {
                opStack.pop(); // discard '('
            }
        } else {
            // Operator: NOT (right-associative), AND / OR (left-associative)
            int prec = precedence(tok.type);
            while (!opStack.isEmpty() && opStack.getTop().type != QueryTokenType::LPAREN) {
                int topPrec = precedence(opStack.getTop().type);
                bool shouldPop = (tok.type == QueryTokenType::NOT)
                                     ? (topPrec > prec)
                                     : (topPrec >= prec);
                if (!shouldPop) break;
                output.push_back(opStack.getTop());
                opStack.pop();
            }
            opStack.push(tok);
        }
    }

    while (!opStack.isEmpty()) {
        if (opStack.getTop().type != QueryTokenType::LPAREN) {
            output.push_back(opStack.getTop());
        }
        opStack.pop();
    }

    return output;
}

std::vector<DocId> QueryProcessor::evalPhrase(const std::string& rawPhrase) const {
    std::vector<std::string> words = ::tokenize(rawPhrase);
    if (words.empty()) return {};

    std::vector<TermId> termIds;
    termIds.reserve(words.size());
    for (const std::string& w : words) {
        TermId id = trie_.find(w);
        if (id == INVALID_TERM_ID) return {};
        termIds.push_back(id);
    }

    if (termIds.size() == 1) {
        return docIdsOf(index_.getPostings(termIds[0]));
    }

    std::vector<DocId> matchedDocs;
    const std::vector<Posting>& firstList = index_.getPostings(termIds[0]);

    for (const Posting& p0 : firstList) {
        DocId doc = p0.doc;
        const std::vector<int>* prevPositions = &p0.positions;
        bool fullMatch = true;

        for (size_t step = 1; step < termIds.size(); step++) {
            const std::vector<Posting>& nextList = index_.getPostings(termIds[step]);
            // Binary search for `doc` in sorted `nextList`
            size_t lo = 0, hi = nextList.size();
            const Posting* foundPosting = nullptr;
            while (lo < hi) {
                size_t mid = lo + (hi - lo) / 2;
                if (nextList[mid].doc == doc) {
                    foundPosting = &nextList[mid];
                    break;
                } else if (nextList[mid].doc < doc) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }

            if (!foundPosting || !hasPhraseMatch(*prevPositions, foundPosting->positions)) {
                fullMatch = false;
                break;
            }
            prevPositions = &foundPosting->positions;
        }

        if (fullMatch) {
            matchedDocs.push_back(doc);
        }
    }

    return matchedDocs;
}

std::vector<DocId> QueryProcessor::negateDocs(const std::vector<DocId>& docs) const {
    std::vector<DocId> result;
    if (totalDocs_ <= 0) return result;
    result.reserve(static_cast<size_t>(totalDocs_));

    size_t idx = 0;
    for (DocId d = 0; d < totalDocs_; d++) {
        while (idx < docs.size() && docs[idx] < d) {
            idx++;
        }
        if (idx < docs.size() && docs[idx] == d) {
            idx++;
        } else {
            result.push_back(d);
        }
    }
    return result;
}

std::string QueryProcessor::formatPostfix(const std::vector<QueryToken>& postfixTokens) {
    std::ostringstream oss;
    for (size_t i = 0; i < postfixTokens.size(); i++) {
        if (i > 0) oss << ' ';
        if (postfixTokens[i].type == QueryTokenType::PHRASE) {
            oss << '"' << postfixTokens[i].value << '"';
        } else {
            oss << postfixTokens[i].value;
        }
    }
    return oss.str();
}

QueryResult QueryProcessor::evaluate(const std::string& rawQuery) const {
    QueryResult res;
    std::vector<QueryToken> infix = tokenize(rawQuery);
    std::vector<QueryToken> postfix = toPostfix(infix);
    res.postfixTrace = formatPostfix(postfix);

    struct EvalItem {
        std::vector<DocId> docs;
        std::vector<std::string> posTerms;
    };

    Stack<EvalItem> evalStack;

    for (const QueryToken& tok : postfix) {
        if (tok.type == QueryTokenType::TERM) {
            TermId id = trie_.find(tok.value);
            std::vector<DocId> docs = (id == INVALID_TERM_ID)
                                          ? std::vector<DocId>{}
                                          : docIdsOf(index_.getPostings(id));
            evalStack.push({std::move(docs), {tok.value}});
        } else if (tok.type == QueryTokenType::PHRASE) {
            std::vector<DocId> docs = evalPhrase(tok.value);
            std::vector<std::string> phraseWords = ::tokenize(tok.value);
            evalStack.push({std::move(docs), std::move(phraseWords)});
        } else if (tok.type == QueryTokenType::NOT) {
            if (evalStack.isEmpty()) continue;
            EvalItem operand = evalStack.getTop();
            evalStack.pop();
            // Negated terms are excluded from positiveWords
            evalStack.push({negateDocs(operand.docs), {}});
        } else if (tok.type == QueryTokenType::AND || tok.type == QueryTokenType::OR) {
            if (evalStack.size() < 2) continue;
            EvalItem right = evalStack.getTop();
            evalStack.pop();
            EvalItem left = evalStack.getTop();
            evalStack.pop();

            std::vector<DocId> combinedDocs = (tok.type == QueryTokenType::AND)
                                                  ? intersectDocIds(left.docs, right.docs)
                                                  : unionDocIds(left.docs, right.docs);

            std::vector<std::string> mergedTerms = std::move(left.posTerms);
            for (const std::string& w : right.posTerms) {
                bool exists = false;
                for (const std::string& existing : mergedTerms) {
                    if (existing == w) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) mergedTerms.push_back(w);
            }
            evalStack.push({std::move(combinedDocs), std::move(mergedTerms)});
        }
    }

    if (!evalStack.isEmpty()) {
        EvalItem finalItem = evalStack.getTop();
        evalStack.pop();
        res.candidates = std::move(finalItem.docs);
        res.positiveWords = std::move(finalItem.posTerms);
    }

    return res;
}