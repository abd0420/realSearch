#ifndef GRAPH_H
#define GRAPH_H

#include <vector>
#include "core/Types.h"

class Graph {
private:
    std::vector<std::vector<DocId>> adj; // adj[u] = outgoing links  u
    std::vector<int> inDegree;           // inDegree[v] = incoming linksto v
    int edgeCount;

    bool valid(DocId id) const { return id >= 0 && id < static_cast<int>(adj.size()); }

public:
    Graph() : edgeCount(0) {}

    // Reset and allocate space for numDocs vertices (0 .. numDocs - 1)
    void init(int numDocs) {
        clear();
        if (numDocs < 0) numDocs = 0;
        adj.assign(numDocs, std::vector<DocId>());
        inDegree.assign(numDocs, 0);
    }

    // Clear all vertices and edges
    void clear() {
        adj.clear();
        inDegree.clear();
        edgeCount = 0;
    }

    // Add a directed edge from -> to (ignores out-of-bounds, self-loops, duplicates)
    bool addEdge(DocId from, DocId to) {
        if (!valid(from) || !valid(to) || from == to) return false;
        for (size_t i = 0; i < adj[from].size(); i++)
            if (adj[from][i] == to) return false;
        adj[from].push_back(to);
        inDegree[to]++;
        edgeCount++;
        return true;
    }

    // Read-only access to outgoing neighbors of doc id
    const std::vector<DocId>& getNeighbors(DocId id) const {
        static const std::vector<DocId> EMPTY;
        if (!valid(id)) return EMPTY;
        return adj[id];
    }

    // Number of incoming links pointing to doc id
    int getInDegree(DocId id) const { return valid(id) ? inDegree[id] : 0; }

    // Number of outgoing links leaving doc id
    int getOutDegree(DocId id) const { return valid(id) ? static_cast<int>(adj[id].size()) : 0; }

    // Graph dimensions
    int numVertices() const {return static_cast<int>(adj.size());}
    int numEdges() const {return edgeCount; }
};

#endif