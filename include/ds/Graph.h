#ifndef GRAPH_H
#define GRAPH_H

#include <vector>
#include "core/Types.h"

class Graph {
private:
    std::vector<std::vector<DocId>> adj; // adj[u] = outgoing links from doc u
    std::vector<int> inDegree;           // inDegree[v] = incoming links to doc v
    int edgeCount;

public:
    Graph() : edgeCount(0) {}

    // Reset and allocate space for numDocs vertices (0 .. numDocs - 1)
    void init(int numDocs) {}

    // Clear all vertices and edges
    void clear() {}

    // Add a directed edge from -> to (ignores out-of-bounds, self-loops, duplicates)
    bool addEdge(DocId from, DocId to) {}

    // Read-only access to outgoing neighbors of doc id
    const std::vector<DocId>& getNeighbors(DocId id) const {}

    // Number of incoming links pointing to doc id
    int getInDegree(DocId id) const {}

    // Number of outgoing links leaving doc id
    int getOutDegree(DocId id) const {}

    // Graph dimensions
    int numVertices() const {}
    int numEdges() const {}
};

#endif // GRAPH_H