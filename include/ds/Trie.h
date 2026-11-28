#ifndef TRIE_H
#define TRIE_H

#include <vector>
#include <string>
#include <stdexcept>
#include "core/Types.h"


class Trie{
    private:

        static const int ALPHABET = 36;   // 26 letters + 10 digits

        struct TrieNode {
             TrieNode* children[ALPHABET]; //is this valid?
             TermId termId; //node is not end of a complete word yet
         
            TrieNode() : termId(INVALID_TERM_ID) {
                for(int i = 0;i < ALPHABET; i++) children[i] = nullptr;
            }
        };
        // normalizing all words to lowerCase & digits.
        // this is for the number of child slots our Node will contain
        
        TrieNode* root;
        std::vector<std::string> idToWord; //to store each unqiue word at index "termID"
        
        static int charToIndex(char c) {
        if ('a' <= c && c <= 'z') {return c - 'a';}
        if ('0' <= c && c <= '9') {return 26 + (c - '0');}
        return -1; //for any stray puct causing outofbounds
        
        }

        static void destroy(TrieNode* node) {
            if(node == nullptr) {return;}
            for(int i = 0; i < ALPHABET; i++) {
                destroy(node->children[i]);
            }
            delete node;
        }

    public: 
        Trie() : root(new TrieNode()) {}
        ~Trie() {
            destroy(root);
            root = nullptr;
            //idToWord is automatically freed cause it's a vector
        }
        void clear() { //resets the trie for the new dataset
            
            destroy(root);  //destroy old tree
            root = new TrieNode();  // new fresh root
            idToWord.clear(); //reset the vector
        }

        //copy safety   
        Trie(const Trie&) = delete; 
        Trie& operator=(const Trie&) = delete; 
        
        TermId getOrCreate(const std::string& word) {
    
            //validation loop in case a un normalized string comes through
            if (word.empty()) return INVALID_TERM_ID;
            for (char c : word) {
                if (charToIndex(c) == -1) return INVALID_TERM_ID;
            }

            if(word.empty()) {return INVALID_TERM_ID;}

            TrieNode* curr = root;
            for(char c : word) {
                int i = charToIndex(c);
                if(i == -1) {continue;}
                if(curr->children[i] == nullptr) {curr->children[i] = new TrieNode();}
                curr = curr->children[i];
            }
            if(curr->termId == INVALID_TERM_ID) {
                curr->termId = static_cast<TermId>(idToWord.size());
                idToWord.push_back(word);
            }
            return curr->termId;


        }
        
        TermId find(const std::string& word) const {
            
            if(word.empty()) {return INVALID_TERM_ID;}
            
            TrieNode* curr = root;
            
            for(char c : word) {
                int i = charToIndex(c);
                if(i == -1 ) return INVALID_TERM_ID;
                if(curr->children[i] == nullptr) {return INVALID_TERM_ID;}
                
                curr = curr->children[i];
            }
            return curr->termId;
        
        }
        
        //gets us the word that's referenced by the termID given as argument
        const std::string& getWord(TermId id) const {
            static const std::string EMPTY_WORD = "";
            if( id < 0 || id >= static_cast<int>(idToWord.size())) {
                return EMPTY_WORD;
            }
            return idToWord[id];
        }
        
        int size() const {return static_cast<int>(idToWord.size());}

};

#endif