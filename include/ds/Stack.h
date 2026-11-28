#ifndef STACK_H
#define STACK_H
#include <stdexcept>

template <typename T>
class Stack{
    private:
        struct Node{
            T data;
            Node* next;

            Node(const T& value) : data(value), next(nullptr) {}
        };

        Node* top;
        int count;
    public:
        Stack() : top(nullptr), count(0) {}
        ~Stack() {clear();}

        Stack(const Stack &obj) = delete;
        Stack& operator=(const Stack &other) = delete;

        void clear() {
            while(!isEmpty()) {
                pop();
            }
            top = nullptr;
        }
        
        bool isEmpty() const {return count == 0;}
        int size() const {return count;}

        void push(const T& value) {
            Node* temp = new Node(value);
            temp->next = top;
            top = temp;
            count++;
        }
        
        void pop() {
            if(isEmpty()) {throw std::underflow_error("Stack is empty\n");}
            Node* toDelete = top;
            top = top->next;
            delete toDelete;
            count--;
        }

        T& getTop() {
            if(isEmpty()) {throw std::underflow_error("Stack is empty\n");}
            return top->data;
        }
        
        const T& getTop() const {
            if(isEmpty()) {throw std::underflow_error("Stack is empty\n");}
            return top->data;
        }


};


#endif