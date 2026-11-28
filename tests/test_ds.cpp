#include <iostream>
#include <string>
#include "ds/Trie.h"
#include <cassert>
#include "ds/Queue.h"
#include "ds/LinkedList.h"
#include "ds/Stack.h"


int main() {
    //queue tests
    Queue<std::string> crawlQueue;
    assert(crawlQueue.isEmpty());

    crawlQueue.enqueue("index.html");
    crawlQueue.enqueue("linked_list.html");
    crawlQueue.enqueue("bst.html");

    assert(crawlQueue.size() == 3);
    assert(crawlQueue.getFront() == "index.html");

    crawlQueue.dequeue();
    assert(crawlQueue.getFront() == "linked_list.html");
    assert(crawlQueue.size() == 2);

    crawlQueue.clear();
    assert(crawlQueue.isEmpty());
    assert(crawlQueue.size() == 0);

    //LinkedList Tests
    LinkedList<int> hitList;
    assert(hitList.isEmpty());
    assert(hitList.find(10) == nullptr);

    hitList.pushBack(10);
    hitList.pushBack(20);
    hitList.pushFront(5); 

    assert(hitList.size() == 3);
    assert(hitList.getHead()->data == 5);
    assert(hitList.getHead()->next->data == 10);

    int* found = hitList.find(20);
    assert(found != nullptr && *found == 20);
    assert(hitList.find(99) == nullptr);

    hitList.deleteList();
    assert(hitList.isEmpty());
    assert(hitList.size() == 0);
    assert(hitList.getHead() == nullptr);

    // STACK
    Stack<std::string> opStack;
    assert(opStack.isEmpty());
    assert(opStack.size() == 0);

    // Test underflow exception on empty stack
    bool threwUnderflow = false;
    try {
        opStack.pop();
    } catch (const std::underflow_error&) {
        threwUnderflow = true;
    }
    assert(threwUnderflow);

    // Push multiple items and verify LIFO order
    opStack.push("AND");
    opStack.push("OR");
    opStack.push("(");

    assert(!opStack.isEmpty());
    assert(opStack.size() == 3);
    assert(opStack.getTop() == "(");

    opStack.pop();
    assert(opStack.getTop() == "OR");
    assert(opStack.size() == 2);

    // Mutate top via non-const reference
    opStack.getTop() = "NOT";
    assert(opStack.getTop() == "NOT");

    // Clear and verify reuse
    opStack.clear();
    assert(opStack.isEmpty());
    assert(opStack.size() == 0);

    opStack.push("DONE");
    assert(opStack.size() == 1 && opStack.getTop() == "DONE");



    // ---------------- Trie ----------------
    // 3. Trie Tests
    Trie t;
    assert(t.size() == 0 && t.find("binary") == INVALID_TERM_ID);
    assert(t.getOrCreate("binary") == 0);
    assert(t.getOrCreate("tree") == 1);
    assert(t.getOrCreate("graph") == 2);
    assert(t.getOrCreate("tree") == 1);      // duplicate returns same ID
    assert(t.getOrCreate("trees") == 3);
    assert(t.size() == 4);

    assert(t.find("binary") == 0 && t.find("tree") == 1 && t.find("trees") == 3);
    assert(t.find("bin") == INVALID_TERM_ID);
    assert(t.find("tre") == INVALID_TERM_ID);
    assert(t.find("zzz") == INVALID_TERM_ID);
    assert(t.getWord(0) == "binary" && t.getWord(3) == "trees");
    assert(t.getWord(-1) == "" && t.getWord(99) == "");

    // Digits ('0'..'9' -> slots 26..35)
    TermId d0 = t.getOrCreate("0"), d9 = t.getOrCreate("9"), mix = t.getOrCreate("a5b9");
    assert(d0 >= 0 && d9 >= 0 && mix >= 0 && d0 != d9);
    assert(t.find("0") == d0 && t.find("9") == d9 && t.find("a5b9") == mix);
    assert(t.getWord(mix) == "a5b9");

    // Invalid input rejected
    int before = t.size();
    assert(t.getOrCreate("") == INVALID_TERM_ID);
    assert(t.getOrCreate("C++") == INVALID_TERM_ID);
    assert(t.getOrCreate("Tree") == INVALID_TERM_ID);
    assert(t.size() == before);

    t.clear();
    assert(t.size() == 0 && t.find("binary") == INVALID_TERM_ID);
    assert(t.getOrCreate("again") == 0 && t.getWord(0) == "again");


    std::cout << "[PASS] passed all tests!\n";
    return 0;

}