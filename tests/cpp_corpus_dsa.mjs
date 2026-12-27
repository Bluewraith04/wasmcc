// D series: data structures and algorithms (D01 and D02 are in cpp_corpus_examples.mjs).
const c = String.raw;
const AREA = "C++ data structures and algorithms (D series)";
const dsa = (o) => ({ lang: "cpp", area: AREA, stage: 12, status: "supported", ...o });

export const CPP_DSA = [
    // ---------------------------------------------------------------- Linked lists, stacks, queues
    dsa({
        id: "d_doubly_linked_list", title: "D03: Doubly linked list class with copy, insert, erase and reverse",
        code: c`#include <cstdio>
#include <utility>
template <typename T> class List {
    struct Node { T value; Node *prev, *next; };
    Node *head = nullptr, *tail = nullptr;
    int count = 0;
public:
    List() = default;
    List(const List &other) { for (Node *n = other.head; n; n = n->next) push_back(n->value); }
    List &operator=(List other) { swap(other); return *this; }
    ~List() { while (head) { Node *next = head->next; delete head; head = next; } }
    void swap(List &other) {
        std::swap(head, other.head);
        std::swap(tail, other.tail);
        std::swap(count, other.count);
    }
    void push_back(const T &v) { insert(count, v); }
    void push_front(const T &v) { insert(0, v); }
    void insert(int at, const T &v) {
        Node *after = head;
        for (int i = 0; i < at; ++i) after = after->next;
        Node *before = after ? after->prev : tail;
        Node *n = new Node{ v, before, after };
        (before ? before->next : head) = n;
        (after ? after->prev : tail) = n;
        ++count;
    }
    bool erase(const T &v) {
        for (Node *n = head; n; n = n->next) {
            if (n->value != v) continue;
            (n->prev ? n->prev->next : head) = n->next;
            (n->next ? n->next->prev : tail) = n->prev;
            delete n;
            --count;
            return true;
        }
        return false;
    }
    void reverse() {
        for (Node *n = head; n; n = n->prev) std::swap(n->prev, n->next);
        std::swap(head, tail);
    }
    void print() const {
        std::printf("%d:", count);
        for (Node *n = head; n; n = n->next) std::printf(" %d", static_cast<int>(n->value));
        std::printf(" |");
        for (Node *n = tail; n; n = n->prev) std::printf(" %d", static_cast<int>(n->value));
        std::printf("\n");
    }
};
int main() {
    List<int> a;
    for (int i = 1; i <= 5; ++i) a.push_back(i * i);
    a.push_front(0);
    a.insert(3, 7);
    a.print();
    List<int> b = a;
    b.reverse();
    std::printf("%d %d %d\n", b.erase(0), b.erase(25), b.erase(99));
    b.print();
    a = b;
    a.push_back(100);
    a.print();
    b.print();
    List<char> empty;
    empty.reverse();
    empty.print();
    return 0;
}
`,
    }),
    dsa({
        id: "d_circular_list", title: "D04: Circular linked list and the Josephus problem",
        code: c`#include <cstdio>
struct Person { int id; Person *next; };
static Person *make_circle(int n) {
    Person *first = new Person{ 1, nullptr }, *last = first;
    for (int i = 2; i <= n; ++i) last = last->next = new Person{ i, nullptr };
    last->next = first;
    return last;
}
static int survivor(int n, int step) {
    Person *before = make_circle(n);
    while (before->next != before) {
        for (int i = 1; i < step; ++i) before = before->next;
        Person *out = before->next;
        std::printf("%d ", out->id);
        before->next = out->next;
        delete out;
    }
    int id = before->id;
    delete before;
    return id;
}
int main() {
    int left = survivor(7, 3);
    std::printf("-> %d\n", left);
    left = survivor(10, 2);
    std::printf("-> %d\n", left);
    std::printf("-> %d\n", survivor(1, 5));
    return 0;
}
`,
    }),
    dsa({
        id: "d_unique_ptr_list", title: "D05: Singly linked list owned by unique_ptr: reverse and merge",
        code: c`#include <cstdio>
#include <initializer_list>
#include <memory>
#include <utility>
struct Node {
    int value;
    std::unique_ptr<Node> next;
    explicit Node(int v) : value(v) {}
    ~Node() { std::printf("~%d ", value); }
};
using Link = std::unique_ptr<Node>;
static Link make(std::initializer_list<int> values) {
    Link head;
    Link *end = &head;
    for (int v : values) {
        *end = std::make_unique<Node>(v);
        end = &(*end)->next;
    }
    return head;
}
static Link reverse(Link list) {
    Link done;
    while (list) {
        Link rest = std::move(list->next);
        list->next = std::move(done);
        done = std::move(list);
        list = std::move(rest);
    }
    return done;
}
static Link merge(Link a, Link b) {
    Link head;
    Link *end = &head;
    while (a && b) {
        Link &smaller = b->value < a->value ? b : a;
        *end = std::move(smaller);
        smaller = std::move((*end)->next);
        end = &(*end)->next;
    }
    *end = std::move(a ? a : b);
    return head;
}
static bool has_middle(const Link &list, int &middle) {
    const Node *slow = list.get(), *fast = list.get();
    while (fast && fast->next) { slow = slow->next.get(); fast = fast->next->next.get(); }
    if (slow) middle = slow->value;
    return slow != nullptr;
}
static void print(const Link &list) {
    for (const Node *n = list.get(); n; n = n->next.get()) std::printf("%d ", n->value);
    std::printf("\n");
}
int main() {
    Link a = make({ 1, 4, 6, 9 }), b = make({ 2, 3, 6, 10, 12 });
    Link all = merge(std::move(a), std::move(b));
    print(all);
    all = reverse(std::move(all));
    print(all);
    int middle = 0;
    bool found = has_middle(all, middle);
    std::printf("%d %d %d\n", found, middle, has_middle(a, middle));
    all.reset();
    std::printf("\n");
    return 0;
}
`,
    }),
    dsa({
        id: "d_std_list_playlist", status: "limitation", title: "D06: Playlist kept in a std::list with splice, sort and merge",
        note: "<list> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <list>
#include <string>
struct Song { std::string name; int seconds; };
static void show(const char *what, const std::list<Song> &songs) {
    std::printf("%s (%d):", what, (int)songs.size());
    for (const Song &s : songs) std::printf(" %s/%d", s.name.c_str(), s.seconds);
    std::printf("\n");
}
int main() {
    std::list<Song> mine{ { "sea", 200 }, { "sun", 180 }, { "rain", 240 } };
    std::list<Song> yours{ { "moon", 150 }, { "wind", 210 } };
    mine.push_front({ "dawn", 95 });
    mine.emplace_back(Song{ "night", 300 });
    show("mine", mine);
    auto rain = std::find_if(mine.begin(), mine.end(), [](const Song &s) { return s.name == "rain"; });
    mine.splice(mine.begin(), mine, rain);
    show("rain first", mine);
    mine.splice(std::next(mine.begin(), 2), yours);
    show("joined", mine);
    show("yours", yours);
    auto shorter = [](const Song &a, const Song &b) { return a.seconds < b.seconds; };
    mine.sort(shorter);
    show("sorted", mine);
    std::list<Song> more{ { "a", 100 }, { "b", 205 }, { "c", 999 } };
    mine.merge(more, shorter);
    show("merged", mine);
    mine.remove_if([](const Song &s) { return s.seconds > 220; });
    mine.reverse();
    show("short ones", mine);
    for (auto it = mine.begin(); it != mine.end();) it = it->name.size() == 1 ? mine.erase(it) : std::next(it);
    show("long names", mine);
    return 0;
}
`,
    }),
    dsa({
        id: "d_balanced_brackets", title: "D07: Balanced brackets with a linked stack and std::stack",
        code: c`#include <cstdio>
#include <stack>
#include <string>
template <typename T> class LinkedStack {
    struct Node { T value; Node *below; };
    Node *top_ = nullptr;
public:
    LinkedStack() = default;
    LinkedStack(const LinkedStack &) = delete;
    LinkedStack &operator=(const LinkedStack &) = delete;
    ~LinkedStack() { while (!empty()) pop(); }
    bool empty() const { return top_ == nullptr; }
    const T &top() const { return top_->value; }
    void push(const T &v) { top_ = new Node{ v, top_ }; }
    void pop() { Node *n = top_; top_ = n->below; delete n; }
};
template <typename Stack> static int first_error(const std::string &text) {
    const std::string open = "([{", close = ")]}";
    Stack waiting;
    for (std::size_t i = 0; i < text.size(); ++i) {
        std::size_t kind = close.find(text[i]);
        if (open.find(text[i]) != std::string::npos) waiting.push(text[i]);
        else if (kind != std::string::npos) {
            if (waiting.empty() || waiting.top() != open[kind]) return (int)i;
            waiting.pop();
        }
    }
    return waiting.empty() ? -1 : (int)text.size();
}
int main() {
    for (const char *text : { "", "()", "{[a + (b * c)] - d}", "(]", "((x)", "x)", "{[}]", "f(a[i], g{1})" }) {
        int mine = first_error<LinkedStack<char>>(text), std_one = first_error<std::stack<char>>(text);
        std::printf("%-22s %s %d %d\n", text, mine < 0 ? "balanced" : "wrong at", mine, std_one);
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_infix_postfix", title: "D08: Infix to postfix conversion and evaluation with std::stack",
        code: c`#include <cctype>
#include <cstdio>
#include <stack>
#include <string>
static int rank_of(char op) { return op == '^' ? 3 : op == '*' || op == '/' ? 2 : op == '+' || op == '-' ? 1 : 0; }
static std::string to_postfix(const std::string &text) {
    std::string out;
    std::stack<char> ops;
    for (std::size_t i = 0; i < text.size(); ++i) {
        char ch = text[i];
        if (std::isdigit((unsigned char)ch)) {
            while (i < text.size() && std::isdigit((unsigned char)text[i])) out += text[i++];
            out += ' ';
            --i;
        } else if (ch == '(') {
            ops.push(ch);
        } else if (ch == ')') {
            while (ops.top() != '(') { out += ops.top(); out += ' '; ops.pop(); }
            ops.pop();
        } else if (rank_of(ch) > 0) {
            while (!ops.empty() && (rank_of(ops.top()) > rank_of(ch) || (rank_of(ops.top()) == rank_of(ch) && ch != '^'))) {
                out += ops.top();
                out += ' ';
                ops.pop();
            }
            ops.push(ch);
        }
    }
    for (; !ops.empty(); ops.pop()) { out += ops.top(); out += ' '; }
    return out;
}
static long power(long base, long times) { return times == 0 ? 1 : base * power(base, times - 1); }
static long evaluate(const std::string &postfix) {
    std::stack<long> values;
    for (std::size_t i = 0; i < postfix.size(); ++i) {
        char ch = postfix[i];
        if (ch == ' ') continue;
        if (std::isdigit((unsigned char)ch)) {
            long v = 0;
            for (; std::isdigit((unsigned char)postfix[i]); ++i) v = v * 10 + (postfix[i] - '0');
            values.push(v);
            continue;
        }
        long b = values.top();
        values.pop();
        long a = values.top();
        values.pop();
        switch (ch) {
        case '+': values.push(a + b); break;
        case '-': values.push(a - b); break;
        case '*': values.push(a * b); break;
        case '/': values.push(a / b); break;
        case '^': values.push(power(a, b)); break;
        }
    }
    return values.top();
}
int main() {
    for (const char *text : { "1 + 2 * 3", "(1 + 2) * 3", "2 ^ 3 ^ 2", "100 / 5 / 2 - 3", "12 * (30 - 4) + 7 / 2", "42" }) {
        std::string postfix = to_postfix(text);
        std::printf("%s => %s= %ld\n", text, postfix.c_str(), evaluate(postfix));
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_circular_queue", title: "D09: Fixed-size circular queue template",
        code: c`#include <cstdio>
#include <string>
template <typename T, int Capacity> class CircularQueue {
    T items[Capacity];
    int first = 0, count = 0;
public:
    bool full() const { return count == Capacity; }
    bool empty() const { return count == 0; }
    int size() const { return count; }
    bool push(const T &v) {
        if (full()) return false;
        items[(first + count++) % Capacity] = v;
        return true;
    }
    bool pop(T &out) {
        if (empty()) return false;
        out = items[first];
        first = (first + 1) % Capacity;
        --count;
        return true;
    }
    const T &operator[](int i) const { return items[(first + i) % Capacity]; }
};
int main() {
    CircularQueue<int, 4> q;
    int out = 0;
    for (int i = 1; i <= 6; ++i) std::printf("%d", q.push(i));
    std::printf(" size %d\n", q.size());
    for (int round = 0; round < 5; ++round) {
        q.pop(out);
        std::printf("out %d, in %d:", out, q.push(10 * (round + 1)));
        for (int i = 0; i < q.size(); ++i) std::printf(" %d", q[i]);
        std::printf("\n");
    }
    CircularQueue<std::string, 2> words;
    std::string word;
    words.push("a word that is too long for the short buffer");
    words.push("short");
    while (words.pop(word)) std::printf("%s\n", word.c_str());
    std::printf("%d\n", words.pop(word));
    return 0;
}
`,
    }),
    dsa({
        id: "d_linked_queue", title: "D10: Linked queue and std::queue serving customers",
        code: c`#include <cstdio>
#include <queue>
#include <string>
#include <utility>
template <typename T> class LinkedQueue {
    struct Node { T value; Node *next = nullptr; };
    Node *front_ = nullptr, *back_ = nullptr;
    std::size_t size_ = 0;
public:
    LinkedQueue() = default;
    LinkedQueue(const LinkedQueue &) = delete;
    LinkedQueue &operator=(const LinkedQueue &) = delete;
    ~LinkedQueue() { while (!empty()) pop(); }
    bool empty() const { return front_ == nullptr; }
    std::size_t size() const { return size_; }
    T &front() { return front_->value; }
    T &back() { return back_->value; }
    void push(T v) {
        Node *n = new Node{ std::move(v) };
        (back_ ? back_->next : front_) = n;
        back_ = n;
        ++size_;
    }
    void pop() {
        Node *n = front_;
        front_ = n->next;
        if (!front_) back_ = nullptr;
        delete n;
        --size_;
    }
};
struct Customer { std::string name; int work; };
template <typename Queue> static void serve(Queue &line) {
    line.push(Customer{ "Ada", 3 });
    line.push(Customer{ "Ben", 1 });
    line.push(Customer{ "Cleo", 2 });
    line.back().work += 2;
    for (int minute = 1; !line.empty(); ++minute) {
        Customer now = line.front();
        line.pop();
        if (--now.work > 0) line.push(now);
        else std::printf("%s done at %d, %d waiting\n", now.name.c_str(), minute, (int)line.size());
    }
}
int main() {
    LinkedQueue<Customer> mine;
    std::queue<Customer> standard;
    serve(mine);
    serve(standard);
    mine.push({ "left behind", 1 });
    std::printf("%s\n", mine.front().name.c_str());
    return 0;
}
`,
    }),
    dsa({
        id: "d_ring_deque", title: "D11: Growing ring-buffer deque checked against std::deque",
        code: c`#include <cstdio>
#include <deque>
#include <memory>
#include <utility>
template <typename T> class RingDeque {
    std::unique_ptr<T[]> data{ new T[2] };
    int capacity = 2, first = 0, count = 0;
    void grow() {
        std::unique_ptr<T[]> bigger(new T[capacity * 2]);
        for (int i = 0; i < count; ++i) bigger[i] = std::move((*this)[i]);
        data = std::move(bigger);
        capacity *= 2;
        first = 0;
    }
public:
    int size() const { return count; }
    T &operator[](int i) { return data[(first + i) % capacity]; }
    void push_back(T v) { if (count == capacity) grow(); (*this)[count++] = std::move(v); }
    void push_front(T v) {
        if (count == capacity) grow();
        first = (first + capacity - 1) % capacity;
        ++count;
        (*this)[0] = std::move(v);
    }
    void pop_back() { --count; }
    void pop_front() { first = (first + 1) % capacity; --count; }
};
int main() {
    RingDeque<int> mine;
    std::deque<int> standard;
    unsigned seed = 7;
    int same = 0, steps = 2000;
    for (int i = 0; i < steps; ++i) {
        seed = seed * 1103515245u + 12345u;
        int kind = seed / 65536 % 5;
        if (kind < 2 || standard.empty()) { mine.push_back(i); standard.push_back(i); }
        else if (kind == 2) { mine.push_front(-i); standard.push_front(-i); }
        else if (kind == 3) { mine.pop_back(); standard.pop_back(); }
        else { mine.pop_front(); standard.pop_front(); }
        bool equal = mine.size() == (int)standard.size();
        for (int k = 0; equal && k < mine.size(); ++k) equal = mine[k] == standard[k];
        same += equal;
    }
    std::printf("%d of %d steps equal, size %d\n", same, steps, mine.size());
    std::printf("%d %d\n", standard.front(), standard.back());
    return 0;
}
`,
    }),
    dsa({
        id: "d_sliding_window", title: "D12: Largest value of each window with std::deque",
        code: c`#include <cstdio>
#include <deque>
#include <vector>
static std::vector<int> window_max(const std::vector<int> &v, int width) {
    std::vector<int> best;
    std::deque<int> candidates;
    for (int i = 0; i < (int)v.size(); ++i) {
        if (!candidates.empty() && candidates.front() <= i - width) candidates.pop_front();
        while (!candidates.empty() && v[candidates.back()] <= v[i]) candidates.pop_back();
        candidates.push_back(i);
        if (i >= width - 1) best.push_back(v[candidates.front()]);
    }
    return best;
}
int main() {
    std::vector<int> v{ 1, 3, -1, -3, 5, 3, 6, 7, 7, 2, 0, 9 };
    for (int width : { 1, 3, 5, 12 }) {
        std::printf("%d:", width);
        for (int x : window_max(v, width)) std::printf(" %d", x);
        std::printf("\n");
    }
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Trees and heaps
    dsa({
        id: "d_tree_traversals", status: "limitation", title: "D13: Binary tree traversals, recursive and with a stack",
        note: "<stack> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <stack>
#include <vector>
struct Node {
    char key;
    Node *left, *right;
    Node(char k, Node *l = nullptr, Node *r = nullptr) : key(k), left(l), right(r) {}
    ~Node() { delete left; delete right; }
};
using Visit = std::function<void(const Node &)>;
static void preorder(const Node *n, const Visit &f) { if (n) { f(*n); preorder(n->left, f); preorder(n->right, f); } }
static void inorder(const Node *n, const Visit &f) { if (n) { inorder(n->left, f); f(*n); inorder(n->right, f); } }
static void postorder(const Node *n, const Visit &f) { if (n) { postorder(n->left, f); postorder(n->right, f); f(*n); } }
static void inorder_loop(const Node *n, const Visit &f) {
    std::stack<const Node *> path;
    while (n || !path.empty()) {
        for (; n; n = n->left) path.push(n);
        n = path.top();
        path.pop();
        f(*n);
        n = n->right;
    }
}
static void postorder_loop(const Node *root, const Visit &f) {
    std::stack<const Node *, std::vector<const Node *>> todo;
    std::vector<const Node *> order;
    todo.push(root);
    while (!todo.empty()) {
        const Node *n = todo.top();
        todo.pop();
        if (!n) continue;
        order.push_back(n);
        todo.push(n->left);
        todo.push(n->right);
    }
    std::for_each(order.rbegin(), order.rend(), [&f](const Node *n) { f(*n); });
}
static int height(const Node *n) { return n ? 1 + std::max(height(n->left), height(n->right)) : 0; }
static int leaves(const Node *n) { return !n ? 0 : !n->left && !n->right ? 1 : leaves(n->left) + leaves(n->right); }
int main() {
    Node *root = new Node('F', new Node('B', new Node('A'), new Node('D', new Node('C'), new Node('E'))),
                          new Node('G', nullptr, new Node('I', new Node('H'))));
    int nodes = 0;
    Visit show = [&nodes](const Node &n) { std::printf("%c ", n.key); ++nodes; };
    for (auto walk : { preorder, inorder, postorder, inorder_loop, postorder_loop }) {
        walk(root, show);
        std::printf("\n");
    }
    std::printf("%d visits, height %d, %d leaves\n", nodes, height(root), leaves(root));
    delete root;
    return 0;
}
`,
    }),
    dsa({
        id: "d_level_order", status: "limitation", title: "D14: Level-order traversal with std::queue",
        note: "<queue> is not complete yet",
        code: c`#include <cstdio>
#include <memory>
#include <queue>
#include <utility>
#include <vector>
struct Node { int key; std::unique_ptr<Node> left, right; };
static std::unique_ptr<Node> build(const std::vector<int> &keys, std::size_t i = 0) {
    if (i >= keys.size() || keys[i] < 0) return nullptr;
    auto n = std::make_unique<Node>();
    n->key = keys[i];
    n->left = build(keys, 2 * i + 1);
    n->right = build(keys, 2 * i + 2);
    return n;
}
static std::vector<std::vector<int>> levels(const Node *root) {
    std::vector<std::vector<int>> out;
    std::queue<std::pair<const Node *, int>> todo;
    if (root) todo.push({ root, 0 });
    while (!todo.empty()) {
        auto [n, depth] = todo.front();
        todo.pop();
        if ((int)out.size() == depth) out.emplace_back();
        out[depth].push_back(n->key);
        if (n->left) todo.emplace(n->left.get(), depth + 1);
        if (n->right) todo.emplace(n->right.get(), depth + 1);
    }
    return out;
}
int main() {
    auto root = build({ 1, 2, 3, 4, -1, 6, 7, 8, 9, -1, -1, -1, 13 });
    std::size_t widest = 0;
    bool from_left = true;
    for (const auto &level : levels(root.get())) {
        for (std::size_t i = 0; i < level.size(); ++i) std::printf("%d ", level[i]);
        std::printf("| ");
        for (std::size_t i = 0; i < level.size(); ++i) std::printf("%d ", from_left ? level[i] : level[level.size() - 1 - i]);
        std::printf("\n");
        from_left = !from_left;
        if (level.size() > widest) widest = level.size();
    }
    std::printf("widest %d, empty tree has %d levels\n", (int)widest, (int)levels(nullptr).size());
    return 0;
}
`,
    }),
    dsa({
        id: "d_bst", title: "D15: Binary search tree template with removal",
        code: c`#include <cstdio>
#include <string>
#include <vector>
template <typename T> class Tree {
    struct Node { T key; Node *left = nullptr, *right = nullptr; };
    Node *root = nullptr;
    int count = 0;
    Node **place(const T &key) {
        Node **at = &root;
        while (*at && (*at)->key != key) at = key < (*at)->key ? &(*at)->left : &(*at)->right;
        return at;
    }
    static void clear(Node *n) { if (n) { clear(n->left); clear(n->right); delete n; } }
    static void collect(const Node *n, std::vector<T> &out) {
        if (!n) return;
        collect(n->left, out);
        out.push_back(n->key);
        collect(n->right, out);
    }
public:
    Tree() = default;
    Tree(const Tree &) = delete;
    Tree &operator=(const Tree &) = delete;
    ~Tree() { clear(root); }
    int size() const { return count; }
    bool contains(const T &key) { return *place(key) != nullptr; }
    bool insert(const T &key) {
        Node **at = place(key);
        if (*at) return false;
        *at = new Node{ key };
        ++count;
        return true;
    }
    bool remove(const T &key) {
        Node **at = place(key);
        Node *n = *at;
        if (!n) return false;
        if (n->left && n->right) {
            Node **next = &n->right;
            while ((*next)->left) next = &(*next)->left;
            n->key = (*next)->key;
            at = next;
            n = *next;
        }
        *at = n->left ? n->left : n->right;
        delete n;
        --count;
        return true;
    }
    std::vector<T> sorted() const { std::vector<T> out; collect(root, out); return out; }
};
int main() {
    Tree<int> t;
    for (int k : { 50, 30, 70, 20, 40, 60, 80, 35, 45, 65, 30 }) std::printf("%d", t.insert(k));
    std::printf(" size %d\n", t.size());
    for (int k : { 20, 30, 50, 99, 70 }) {
        std::printf("remove %d %s:", k, t.remove(k) ? "ok" : "missing");
        for (int x : t.sorted()) std::printf(" %d", x);
        std::printf("\n");
    }
    std::printf("%d %d %d\n", t.contains(35), t.contains(50), t.size());
    Tree<std::string> words;
    for (const char *w : { "pear", "apple", "fig", "quince", "date" }) words.insert(w);
    words.remove("pear");
    for (const std::string &w : words.sorted()) std::printf("%s ", w.c_str());
    std::printf("\n");
    return 0;
}
`,
    }),
    dsa({
        id: "d_avl_tree", title: "D16: AVL tree with rotations",
        code: c`#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>
struct Node {
    int key, height = 1;
    std::unique_ptr<Node> left, right;
    explicit Node(int k) : key(k) {}
};
using Link = std::unique_ptr<Node>;
static int turns = 0;
static int height(const Link &n) { return n ? n->height : 0; }
static int lean(const Link &n) { return height(n->left) - height(n->right); }
static void update(Link &n) { n->height = 1 + std::max(height(n->left), height(n->right)); }
static void rotate_right(Link &n) {
    Link up = std::move(n->left);
    n->left = std::move(up->right);
    update(n);
    up->right = std::move(n);
    n = std::move(up);
    update(n);
    ++turns;
}
static void rotate_left(Link &n) {
    Link up = std::move(n->right);
    n->right = std::move(up->left);
    update(n);
    up->left = std::move(n);
    n = std::move(up);
    update(n);
    ++turns;
}
static void balance(Link &n) {
    update(n);
    if (lean(n) > 1) {
        if (lean(n->left) < 0) rotate_left(n->left);
        rotate_right(n);
    } else if (lean(n) < -1) {
        if (lean(n->right) > 0) rotate_right(n->right);
        rotate_left(n);
    }
}
static void insert(Link &n, int key) {
    if (!n) { n = std::make_unique<Node>(key); return; }
    if (key == n->key) return;
    insert(key < n->key ? n->left : n->right, key);
    balance(n);
}
static void remove(Link &n, int key) {
    if (!n) return;
    if (key != n->key) {
        remove(key < n->key ? n->left : n->right, key);
    } else if (!n->left || !n->right) {
        n = std::move(n->left ? n->left : n->right);
        return;
    } else {
        const Node *next = n->right.get();
        while (next->left) next = next->left.get();
        n->key = next->key;
        remove(n->right, n->key);
    }
    balance(n);
}
static bool valid(const Link &n, int low, int high) {
    return !n || (n->key > low && n->key < high && std::abs(lean(n)) <= 1 && valid(n->left, low, n->key) && valid(n->right, n->key, high));
}
static void print(const Link &n) {
    if (!n) return;
    std::printf("(");
    print(n->left);
    std::printf("%d", n->key);
    print(n->right);
    std::printf(")");
}
int main() {
    Link root;
    for (int k : { 10, 20, 30, 40, 50, 25 }) {
        insert(root, k);
        print(root);
        std::printf("\n");
    }
    for (int k : { 10, 30, 99 }) {
        remove(root, k);
        print(root);
        std::printf(" %d\n", valid(root, -1000, 1000));
    }
    Link big;
    for (int i = 0; i < 1000; ++i) insert(big, i);
    std::printf("height %d after 1000 in order, valid %d, %d rotations\n", height(big), valid(big, -1, 1000), turns);
    for (int i = 0; i < 1000; i += 2) remove(big, i);
    std::printf("height %d after removing half, valid %d\n", height(big), valid(big, -1, 1000));
    return 0;
}
`,
    }),
    dsa({
        id: "d_word_count_map", status: "limitation", title: "D17: Word counts and an index in std::map",
        note: "<map> is not complete yet",
        code: c`#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
int main() {
    const std::string text = "The cat saw the dog. The dog saw a bird!\nA bird saw nothing;\nthe cat slept.";
    std::map<std::string, int> counts;
    std::map<std::string, std::set<int>> lines;
    std::string word;
    int line = 1;
    for (char ch : text + " ") {
        if (std::isalpha((unsigned char)ch)) { word += (char)std::tolower((unsigned char)ch); continue; }
        if (!word.empty()) { ++counts[word]; lines[word].insert(line); word.clear(); }
        if (ch == '\n') ++line;
    }
    for (const auto &[w, n] : counts) {
        std::printf("%-8s %d on", w.c_str(), n);
        for (int l : lines[w]) std::printf(" %d", l);
        std::printf("\n");
    }
    std::vector<std::pair<std::string, int>> ranked(counts.begin(), counts.end());
    std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    for (std::size_t i = 0; i < 3; ++i) std::printf("%s=%d ", ranked[i].first.c_str(), ranked[i].second);
    auto from_c = counts.lower_bound("c"), to_t = counts.upper_bound("s");
    for (auto it = from_c; it != to_t; ++it) std::printf("%s ", it->first.c_str());
    std::printf("\n%d %d %d\n", (int)counts.size(), (int)counts.count("cow"), counts.find("cat") != counts.end());
    return 0;
}
`,
    }),
    dsa({
        id: "d_binary_heap", title: "D18: Binary heap template with a comparator",
        code: c`#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>
template <typename T, typename Before = std::less<T>> class Heap {
    std::vector<T> items;
    Before before;
    void up(std::size_t i) {
        while (i > 0 && before(items[i], items[(i - 1) / 2])) {
            std::swap(items[i], items[(i - 1) / 2]);
            i = (i - 1) / 2;
        }
    }
    void down(std::size_t i) {
        for (;;) {
            std::size_t best = i;
            for (std::size_t child = 2 * i + 1; child <= 2 * i + 2; ++child)
                if (child < items.size() && before(items[child], items[best])) best = child;
            if (best == i) return;
            std::swap(items[i], items[best]);
            i = best;
        }
    }
public:
    explicit Heap(Before b = Before()) : before(b) {}
    Heap(std::vector<T> start, Before b = Before()) : items(std::move(start)), before(b) {
        for (std::size_t i = items.size() / 2; i-- > 0;) down(i);
    }
    bool empty() const { return items.empty(); }
    const T &top() const { return items.front(); }
    void push(T v) { items.push_back(std::move(v)); up(items.size() - 1); }
    T pop() {
        T out = std::move(items.front());
        items.front() = std::move(items.back());
        items.pop_back();
        if (!items.empty()) down(0);
        return out;
    }
};
int main() {
    Heap<int> small({ 9, 4, 7, 1, 8, 2, 6 });
    small.push(3);
    small.push(0);
    while (!small.empty()) std::printf("%d ", small.pop());
    std::printf("\n");
    Heap<double, std::greater<double>> large;
    for (double x : { 2.5, 9.25, -1.0, 4.0 }) large.push(x);
    double first = large.pop(), second = large.pop();
    std::printf("%.2f %.2f %.2f\n", first, second, large.top());
    auto shorter = [](const std::string &a, const std::string &b) { return a.size() < b.size(); };
    Heap<std::string, decltype(shorter)> words(shorter);
    for (const char *w : { "banana", "fig", "cherries", "a much longer piece of text", "kiwi" }) words.push(w);
    while (!words.empty()) std::printf("[%s] ", words.pop().c_str());
    std::printf("\n");
    return 0;
}
`,
    }),
    dsa({
        id: "d_heap_sort", title: "D19: Heap sort by hand and with the heap algorithms",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <vector>
static void sift(int *a, int n, int i) {
    for (int child = 2 * i + 1; child < n; child = 2 * i + 1) {
        if (child + 1 < n && a[child + 1] > a[child]) ++child;
        if (a[i] >= a[child]) return;
        std::swap(a[i], a[child]);
        i = child;
    }
}
static void heap_sort(int *a, int n) {
    for (int i = n / 2 - 1; i >= 0; --i) sift(a, n, i);
    for (int end = n - 1; end > 0; --end) { std::swap(a[0], a[end]); sift(a, end, 0); }
}
int main() {
    int a[] = { 12, 11, 13, 5, 6, 7, -3, 11, 0, 42 };
    const int n = sizeof a / sizeof a[0];
    std::vector<int> v(a, a + n);
    heap_sort(a, n);
    for (int x : a) std::printf("%d ", x);
    std::printf("\n");
    std::make_heap(v.begin(), v.end(), std::greater<>());
    std::sort_heap(v.begin(), v.end(), std::greater<>());
    for (int x : v) std::printf("%d ", x);
    std::printf("\n%d\n", std::equal(v.rbegin(), v.rend(), a));
    std::vector<int> many;
    unsigned x = 1;
    for (int i = 0; i < 3000; ++i) { x = x * 69069u + 1u; many.push_back((int)(x >> 8) % 10007); }
    std::vector<int> copy = many;
    heap_sort(many.data(), (int)many.size());
    std::sort(copy.begin(), copy.end());
    std::printf("%d %d %d\n", many == copy, many.front(), many.back());
    return 0;
}
`,
    }),
    dsa({
        id: "d_task_scheduler", status: "limitation", title: "D20: Task scheduling with std::priority_queue and comparators",
        note: "<queue> is not complete yet",
        code: c`#include <cstdio>
#include <functional>
#include <queue>
#include <string>
#include <utility>
#include <vector>
struct Task {
    std::string name;
    int priority, order;
    bool operator<(const Task &other) const {
        return priority != other.priority ? priority < other.priority : order > other.order;
    }
};
static int merge_cost(const std::vector<int> &sizes) {
    std::priority_queue<int, std::vector<int>, std::greater<int>> q(sizes.begin(), sizes.end());
    int cost = 0;
    while (q.size() > 1) {
        int a = q.top();
        q.pop();
        int b = q.top();
        q.pop();
        cost += a + b;
        q.push(a + b);
    }
    return cost;
}
int main() {
    std::priority_queue<Task> tasks;
    int order = 0;
    tasks.push({ "write", 2, order++ });
    tasks.push({ "rest", 1, order++ });
    tasks.emplace(Task{ "fix", 5, order++ });
    tasks.push({ "test", 5, order++ });
    tasks.push({ "read", 2, order++ });
    while (!tasks.empty()) {
        std::printf("%s(%d) ", tasks.top().name.c_str(), tasks.top().priority);
        tasks.pop();
    }
    std::printf("\n%d %d\n", merge_cost({ 20, 4, 8, 2 }), merge_cost({ 5 }));
    auto later = [](const std::pair<int, char> &a, const std::pair<int, char> &b) { return a.first > b.first; };
    std::priority_queue<std::pair<int, char>, std::vector<std::pair<int, char>>, decltype(later)> events(later);
    events.emplace(30, 'c');
    events.emplace(10, 'a');
    events.emplace(20, 'b');
    for (; !events.empty(); events.pop()) {
        auto [time, what] = events.top();
        std::printf("%d%c ", time, what);
    }
    std::vector<int> v{ 5, 1, 9, 3, 7, 6 };
    std::priority_queue<int> largest;
    for (int x : v) { largest.push(x); if (largest.size() > 3) largest.pop(); }
    std::printf("| third smallest %d\n", largest.top());
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Hash tables
    dsa({
        id: "d_hash_chaining", title: "D21: Hash table with chaining that grows",
        code: c`#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
template <typename K, typename V, typename Hash = std::hash<K>> class HashMap {
    struct Entry { K key; V value; std::unique_ptr<Entry> next; };
    std::vector<std::unique_ptr<Entry>> buckets{ 4 };
    std::size_t count = 0;
    std::unique_ptr<Entry> &slot(const K &key) {
        auto *at = &buckets[Hash()(key) % buckets.size()];
        while (*at && !((*at)->key == key)) at = &(*at)->next;
        return *at;
    }
    void grow() {
        std::vector<std::unique_ptr<Entry>> old(buckets.size() * 2);
        old.swap(buckets);
        for (auto &chain : old) {
            while (chain) {
                std::unique_ptr<Entry> entry = std::move(chain);
                chain = std::move(entry->next);
                slot(entry->key) = std::move(entry);
            }
        }
    }
public:
    std::size_t size() const { return count; }
    std::size_t bucket_count() const { return buckets.size(); }
    V *find(const K &key) { auto &at = slot(key); return at ? &at->value : nullptr; }
    V &operator[](const K &key) {
        if (V *found = find(key)) return *found;
        if (count >= buckets.size()) grow();
        auto &at = slot(key);
        at.reset(new Entry{ key, V(), nullptr });
        ++count;
        return at->value;
    }
    bool erase(const K &key) {
        auto &at = slot(key);
        if (!at) return false;
        at = std::move(at->next);
        --count;
        return true;
    }
};
struct LengthHash { std::size_t operator()(const std::string &s) const { return s.size(); } };
int main() {
    HashMap<int, int> squares;
    for (int i = 0; i < 100; ++i) squares[i * 7] = i * i;
    std::printf("%d in %d buckets, %d\n", (int)squares.size(), (int)squares.bucket_count(), *squares.find(70));
    bool once = squares.erase(70), twice = squares.erase(70);
    std::printf("%d %d %d\n", once, twice, squares.find(70) == nullptr);
    HashMap<std::string, std::string, LengthHash> capitals;
    capitals["Nigeria"] = "Abuja";
    capitals["Finland"] = "Helsinki";
    capitals["Bolivia"] = "Sucre";
    capitals["Kenya"] = "Nairobi";
    capitals["Finland"] += " (north)";
    capitals.erase("Nigeria");
    for (const char *name : { "Nigeria", "Finland", "Bolivia", "Kenya", "Peru" }) {
        std::string *found = capitals.find(name);
        std::printf("%s: %s\n", name, found ? found->c_str() : "?");
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_hash_open", title: "D22: Hash set with open addressing and tombstones",
        code: c`#include <cstdio>
#include <vector>
class OpenSet {
    enum class State : unsigned char { empty, used, erased };
    struct Slot { int key = 0; State state = State::empty; };
    std::vector<Slot> slots;
    int used = 0;
public:
    int probes = 0;
    explicit OpenSet(int size) : slots(size) {}
    int size() const { return used; }
    int locate(int key) {
        int n = (int)slots.size();
        for (int i = 0, at = ((key % n) + n) % n; i < n; ++i, at = (at + 1) % n) {
            ++probes;
            if (slots[at].state == State::empty) return -1;
            if (slots[at].state == State::used && slots[at].key == key) return at;
        }
        return -1;
    }
    bool insert(int key) {
        int n = (int)slots.size();
        if (locate(key) >= 0 || used == n) return false;
        int at = ((key % n) + n) % n;
        while (slots[at].state == State::used) at = (at + 1) % n;
        slots[at].key = key;
        slots[at].state = State::used;
        ++used;
        return true;
    }
    bool erase(int key) {
        int at = locate(key);
        if (at < 0) return false;
        slots[at].state = State::erased;
        --used;
        return true;
    }
    void print() const {
        for (const Slot &s : slots) {
            if (s.state == State::used) std::printf("%d ", s.key);
            else std::printf("%c ", s.state == State::empty ? '.' : 'x');
        }
        std::printf("(%d)\n", used);
    }
};
int main() {
    OpenSet set(7);
    for (int k : { 10, 3, 17, 24, -4, 3 }) std::printf("%d", set.insert(k));
    std::printf("\n");
    set.print();
    std::printf("%d %d\n", set.erase(3), set.erase(5));
    set.print();
    std::printf("%d %d\n", set.locate(24) >= 0, set.locate(3) >= 0);
    for (int k : { 31, 1, 2, 99 }) std::printf("%d", set.insert(k));
    std::printf("\n");
    set.print();
    std::printf("%d probes\n", set.probes);
    return 0;
}
`,
    }),
    dsa({
        id: "d_unordered_lookups", status: "limitation", title: "D23: Pairs, anagrams and duplicates with unordered containers",
        note: "<unordered_map> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
static std::pair<int, int> two_sum(const std::vector<int> &v, int target) {
    std::unordered_map<int, int> seen;
    for (int i = 0; i < (int)v.size(); ++i) {
        auto other = seen.find(target - v[i]);
        if (other != seen.end()) return { other->second, i };
        seen[v[i]] = i;
    }
    return { -1, -1 };
}
static std::vector<std::vector<std::string>> group_anagrams(const std::vector<std::string> &words) {
    std::unordered_map<std::string, std::vector<std::string>> groups;
    for (const std::string &w : words) {
        std::string key = w;
        std::sort(key.begin(), key.end());
        groups[key].push_back(w);
    }
    std::vector<std::vector<std::string>> out;
    for (auto &entry : groups) out.push_back(std::move(entry.second));
    std::sort(out.begin(), out.end());
    return out;
}
static int longest_run(const std::vector<int> &v) {
    std::unordered_set<int> all(v.begin(), v.end());
    int best = 0;
    for (int x : all) {
        if (all.count(x - 1)) continue;
        int length = 1;
        while (all.count(x + length)) ++length;
        best = std::max(best, length);
    }
    return best;
}
int main() {
    auto [a, b] = two_sum({ 2, 7, 11, 15, -4 }, 7);
    auto none = two_sum({ 1, 2 }, 100);
    std::printf("%d %d %d\n", a, b, none.first);
    for (const auto &group : group_anagrams({ "eat", "tea", "tan", "ate", "nat", "bat" })) {
        for (const std::string &w : group) std::printf("%s ", w.c_str());
        std::printf("| ");
    }
    std::printf("\n%d\n", longest_run({ 100, 4, 200, 1, 3, 2, 5, 201, 3 }));
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Graphs
    dsa({
        id: "d_graph_matrix", title: "D24: Graph as an adjacency matrix with BFS and DFS",
        code: c`#include <cstdio>
#include <queue>
#include <stack>
#include <vector>
class Graph {
    int n;
    std::vector<std::vector<bool>> edge;
    void visit(int at, std::vector<bool> &seen, std::vector<int> &order) const {
        seen[at] = true;
        order.push_back(at);
        for (int to = 0; to < n; ++to) if (edge[at][to] && !seen[to]) visit(to, seen, order);
    }
public:
    explicit Graph(int nodes) : n(nodes), edge(nodes, std::vector<bool>(nodes)) {}
    void connect(int a, int b) { edge[a][b] = edge[b][a] = true; }
    int degree(int a) const { int d = 0; for (bool e : edge[a]) d += e; return d; }
    std::vector<int> bfs(int start) const {
        std::vector<int> order;
        std::vector<bool> seen(n);
        std::queue<int> todo;
        todo.push(start);
        seen[start] = true;
        while (!todo.empty()) {
            int at = todo.front();
            todo.pop();
            order.push_back(at);
            for (int to = 0; to < n; ++to) if (edge[at][to] && !seen[to]) { seen[to] = true; todo.push(to); }
        }
        return order;
    }
    std::vector<int> dfs(int start) const {
        std::vector<int> order;
        std::vector<bool> seen(n);
        visit(start, seen, order);
        return order;
    }
    std::vector<int> dfs_stack(int start) const {
        std::vector<int> order;
        std::vector<bool> seen(n);
        std::stack<int> todo;
        todo.push(start);
        while (!todo.empty()) {
            int at = todo.top();
            todo.pop();
            if (seen[at]) continue;
            seen[at] = true;
            order.push_back(at);
            for (int to = n; to-- > 0;) if (edge[at][to] && !seen[to]) todo.push(to);
        }
        return order;
    }
};
static void print(const char *name, const std::vector<int> &order) {
    std::printf("%s:", name);
    for (int x : order) std::printf(" %d", x);
    std::printf("\n");
}
int main() {
    Graph g(8);
    const int edges[][2] = { { 0, 1 }, { 0, 3 }, { 1, 2 }, { 1, 4 }, { 3, 4 }, { 4, 5 }, { 2, 5 }, { 6, 7 } };
    for (auto &e : edges) g.connect(e[0], e[1]);
    print("bfs", g.bfs(0));
    print("dfs", g.dfs(0));
    print("dfs with a stack", g.dfs_stack(0));
    print("other part", g.bfs(7));
    for (int i = 0; i < 8; ++i) std::printf("%d", g.degree(i));
    std::printf("\n");
    return 0;
}
`,
    }),
    dsa({
        id: "d_graph_lists", status: "limitation", title: "D25: Shortest paths and connected parts with adjacency lists",
        note: "<map> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <list>
#include <map>
#include <queue>
#include <string>
#include <vector>
using Graph = std::map<std::string, std::list<std::string>>;
static void connect(Graph &g, const std::string &a, const std::string &b) { g[a].push_back(b); g[b].push_back(a); }
static std::vector<std::string> path(const Graph &g, const std::string &from, const std::string &to) {
    std::map<std::string, std::string> came_from{ { from, from } };
    std::queue<std::string> todo;
    todo.push(from);
    while (!todo.empty() && came_from.count(to) == 0) {
        std::string at = todo.front();
        todo.pop();
        for (const std::string &next : g.at(at))
            if (came_from.emplace(next, at).second) todo.push(next);
    }
    std::vector<std::string> out;
    if (!came_from.count(to)) return out;
    for (std::string at = to; at != from; at = came_from[at]) out.push_back(at);
    out.push_back(from);
    std::reverse(out.begin(), out.end());
    return out;
}
static int parts(const Graph &g) {
    std::map<std::string, int> part;
    int count = 0;
    for (const auto &[start, unused] : g) {
        if (part.count(start)) continue;
        std::vector<std::string> todo{ start };
        part[start] = ++count;
        while (!todo.empty()) {
            std::string at = todo.back();
            todo.pop_back();
            for (const auto &next : g.find(at)->second) if (part.insert({ next, count }).second) todo.push_back(next);
        }
    }
    for (const auto &[name, number] : part) std::printf("%s:%d ", name.c_str(), number);
    std::printf("\n");
    return count;
}
int main() {
    Graph g;
    connect(g, "Lagos", "Ibadan");
    connect(g, "Ibadan", "Ilorin");
    connect(g, "Lagos", "Benin");
    connect(g, "Benin", "Enugu");
    connect(g, "Ilorin", "Abuja");
    connect(g, "Enugu", "Makurdi");
    connect(g, "Makurdi", "Abuja");
    connect(g, "Kano", "Kaduna");
    for (const char *to : { "Abuja", "Makurdi", "Lagos", "Kano" }) {
        std::vector<std::string> p = path(g, "Lagos", to);
        for (const std::string &town : p) std::printf("%s ", town.c_str());
        std::printf("(%d)\n", (int)p.size() - 1);
    }
    std::printf("%d parts\n", parts(g));
    return 0;
}
`,
    }),
    dsa({
        id: "d_dijkstra", status: "limitation", title: "D26: Dijkstra's shortest paths with a priority queue of pairs",
        note: "<queue> is not complete yet",
        code: c`#include <climits>
#include <cstdio>
#include <functional>
#include <queue>
#include <utility>
#include <vector>
using Edge = std::pair<int, int>;
static std::vector<int> dijkstra(const std::vector<std::vector<Edge>> &graph, int start, std::vector<int> &from) {
    std::vector<int> best(graph.size(), INT_MAX);
    from.assign(graph.size(), -1);
    std::priority_queue<Edge, std::vector<Edge>, std::greater<>> pq;
    pq.push({ 0, start });
    best[start] = 0;
    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d > best[u]) continue;
        for (auto [v, w] : graph[u]) {
            if (d + w >= best[v]) continue;
            best[v] = d + w;
            from[v] = u;
            pq.emplace(best[v], v);
        }
    }
    return best;
}
int main() {
    std::vector<std::vector<Edge>> graph(7);
    const int edges[][3] = { { 0, 1, 4 }, { 0, 2, 1 }, { 2, 1, 2 }, { 1, 3, 5 }, { 2, 3, 8 }, { 3, 4, 3 }, { 2, 5, 10 }, { 4, 5, 1 } };
    for (const auto &[a, b, w] : edges) {
        graph[a].push_back({ b, w });
        graph[b].emplace_back(a, w);
    }
    std::vector<int> from;
    std::vector<int> best = dijkstra(graph, 0, from);
    for (int v = 0; v < (int)best.size(); ++v) {
        if (best[v] == INT_MAX) { std::printf("%d: no path\n", v); continue; }
        std::printf("%d: %d by", v, best[v]);
        for (int at = v; at != -1; at = from[at]) std::printf(" %d", at);
        std::printf("\n");
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_prim", status: "limitation", title: "D27: Prim's minimum spanning tree",
        note: "<queue> and <tuple> are not complete yet",
        code: c`#include <cstdio>
#include <limits>
#include <queue>
#include <tuple>
#include <vector>
static int prim_matrix(const std::vector<std::vector<int>> &w) {
    const int none = std::numeric_limits<int>::max();
    int n = (int)w.size(), total = 0;
    std::vector<int> cost(n, none), parent(n, -1);
    std::vector<bool> done(n);
    cost[0] = 0;
    for (int round = 0; round < n; ++round) {
        int at = -1;
        for (int i = 0; i < n; ++i) if (!done[i] && (at < 0 || cost[i] < cost[at])) at = i;
        done[at] = true;
        total += cost[at];
        if (parent[at] >= 0) std::printf("%d-%d(%d) ", parent[at], at, cost[at]);
        for (int i = 0; i < n; ++i) if (w[at][i] && !done[i] && w[at][i] < cost[i]) { cost[i] = w[at][i]; parent[i] = at; }
    }
    return total;
}
static int prim_queue(const std::vector<std::vector<int>> &w) {
    using Item = std::tuple<int, int, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    std::vector<bool> done(w.size());
    int total = 0;
    q.push(std::make_tuple(0, 0, 0));
    while (!q.empty()) {
        auto [cost, at, parent] = q.top();
        q.pop();
        if (done[at]) continue;
        done[at] = true;
        total += cost;
        for (int i = 0; i < (int)w.size(); ++i) if (w[at][i] && !done[i]) q.emplace(w[at][i], i, at);
    }
    return total;
}
int main() {
    std::vector<std::vector<int>> w{ { 0, 2, 0, 6, 0 }, { 2, 0, 3, 8, 5 }, { 0, 3, 0, 0, 7 }, { 6, 8, 0, 0, 9 }, { 0, 5, 7, 9, 0 } };
    int a = prim_matrix(w), b = prim_queue(w);
    std::printf("= %d %d\n", a, b);
    return 0;
}
`,
    }),
    dsa({
        id: "d_kruskal", title: "D28: Kruskal's minimum spanning tree with union-find",
        code: c`#include <algorithm>
#include <cstdio>
#include <numeric>
#include <vector>
class UnionFind {
    std::vector<int> parent, size;
public:
    int sets;
    explicit UnionFind(int n) : parent(n), size(n, 1), sets(n) { std::iota(parent.begin(), parent.end(), 0); }
    int find(int x) { return parent[x] == x ? x : parent[x] = find(parent[x]); }
    bool join(int a, int b) {
        a = find(a);
        b = find(b);
        if (a == b) return false;
        if (size[a] < size[b]) std::swap(a, b);
        parent[b] = a;
        size[a] += size[b];
        --sets;
        return true;
    }
    int size_of(int x) { return size[find(x)]; }
};
struct Edge { char a, b; int weight; };
int main() {
    std::vector<Edge> edges{ { 'A', 'B', 7 }, { 'A', 'D', 5 }, { 'B', 'C', 8 }, { 'B', 'D', 9 }, { 'B', 'E', 7 }, { 'C', 'E', 5 },
                             { 'D', 'E', 15 }, { 'D', 'F', 6 }, { 'E', 'F', 8 }, { 'E', 'G', 9 }, { 'F', 'G', 11 } };
    std::sort(edges.begin(), edges.end(), [](const Edge &x, const Edge &y) {
        if (x.weight != y.weight) return x.weight < y.weight;
        return x.a != y.a ? x.a < y.a : x.b < y.b;
    });
    UnionFind sets(8);
    int total = 0;
    for (const auto &[a, b, weight] : edges) {
        if (!sets.join(a - 'A', b - 'A')) continue;
        std::printf("%c%c%d ", a, b, weight);
        total += weight;
    }
    std::printf("= %d, %d sets, G's set has %d, H's has %d\n", total, sets.sets, sets.size_of(6), sets.size_of(7));
    return 0;
}
`,
    }),
    dsa({
        id: "d_topological_sort", status: "limitation", title: "D29: Topological sort, and finding a cycle",
        note: "<queue> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <vector>
using Graph = std::map<std::string, std::set<std::string>>;
static std::vector<std::string> kahn(const Graph &g) {
    std::map<std::string, int> waiting;
    for (const auto &[node, nexts] : g) {
        waiting[node];
        for (const auto &next : nexts) ++waiting[next];
    }
    std::priority_queue<std::string, std::vector<std::string>, std::greater<std::string>> ready;
    for (const auto &[node, count] : waiting) if (count == 0) ready.push(node);
    std::vector<std::string> order;
    while (!ready.empty()) {
        std::string node = ready.top();
        ready.pop();
        order.push_back(node);
        auto found = g.find(node);
        if (found == g.end()) continue;
        for (const auto &next : found->second) if (--waiting[next] == 0) ready.push(next);
    }
    if (order.size() != waiting.size()) order.clear();
    return order;
}
static bool has_cycle(const Graph &g) {
    enum Colour { white, grey, black };
    std::map<std::string, Colour> colour;
    std::function<bool(const std::string &)> visit = [&](const std::string &node) {
        if (colour[node] != white) return colour[node] == grey;
        colour[node] = grey;
        auto found = g.find(node);
        if (found != g.end()) for (const auto &next : found->second) if (visit(next)) return true;
        colour[node] = black;
        return false;
    };
    return std::any_of(g.begin(), g.end(), [&](const auto &entry) { return visit(entry.first); });
}
int main() {
    Graph courses{ { "maths1", { "maths2", "physics" } }, { "maths2", { "numerics" } }, { "coding", { "structures", "numerics" } },
                   { "structures", { "algorithms" } } };
    for (int round = 0; round < 2; ++round) {
        for (const std::string &name : kahn(courses)) std::printf("%s ", name.c_str());
        std::printf("cycle %d\n", has_cycle(courses));
        courses["algorithms"].insert("coding");
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_floyd_warshall", title: "D30: Floyd-Warshall and Bellman-Ford shortest paths",
        code: c`#include <array>
#include <cstdio>
#include <vector>
constexpr int N = 5, INF = 1000000000;
using Matrix = std::array<std::array<int, N>, N>;
struct Edge { int from, to, cost; };
static void print(const Matrix &m) {
    for (const auto &row : m) {
        for (int x : row) x >= INF ? std::printf("  --") : std::printf("%4d", x);
        std::printf("\n");
    }
}
static bool bellman_ford(const std::vector<Edge> &edges, int start, std::vector<int> &cost) {
    cost.assign(N, INF);
    cost[start] = 0;
    for (int round = 1; round <= N; ++round) {
        bool changed = false;
        for (auto [from, to, c] : edges)
            if (cost[from] < INF && cost[from] + c < cost[to]) { cost[to] = cost[from] + c; changed = true; }
        if (!changed) return true;
    }
    return false;
}
int main() {
    std::vector<Edge> edges{ { 0, 1, 3 }, { 0, 2, 8 }, { 0, 4, -4 }, { 1, 3, 1 }, { 1, 4, 7 }, { 2, 1, 4 }, { 3, 0, 2 }, { 3, 2, -5 }, { 4, 3, 6 } };
    Matrix cost, next;
    for (int i = 0; i < N; ++i) for (int j = 0; j < N; ++j) { cost[i][j] = i == j ? 0 : INF; next[i][j] = j; }
    for (const Edge &e : edges) cost[e.from][e.to] = e.cost;
    for (int k = 0; k < N; ++k)
        for (int i = 0; i < N; ++i)
            for (int j = 0; j < N; ++j)
                if (cost[i][k] < INF && cost[k][j] < INF && cost[i][k] + cost[k][j] < cost[i][j]) {
                    cost[i][j] = cost[i][k] + cost[k][j];
                    next[i][j] = next[i][k];
                }
    print(cost);
    std::printf("0");
    for (int at = 0; at != 1;) { at = next[at][1]; std::printf(" > %d", at); }
    std::printf("\n");
    std::vector<int> from_zero;
    bool ok = bellman_ford(edges, 0, from_zero);
    std::printf("%d:", ok);
    for (int j = 0; j < N; ++j) std::printf(" %d", from_zero[j] == cost[0][j]);
    edges.push_back({ 1, 0, -10 });
    std::printf(" | %d\n", bellman_ford(edges, 0, from_zero));
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Sorting and searching
    dsa({
        id: "d_simple_sorts", title: "D31: Bubble, selection, insertion and shell sort with counts",
        code: c`#include <cstdio>
#include <utility>
#include <vector>
struct Work { int compares = 0, moves = 0; };
template <typename T> static Work bubble(std::vector<T> &v) {
    Work w;
    for (std::size_t end = v.size(); end > 1;) {
        std::size_t last = 0;
        for (std::size_t i = 1; i < end; ++i) {
            ++w.compares;
            if (v[i] < v[i - 1]) { std::swap(v[i], v[i - 1]); ++w.moves; last = i; }
        }
        end = last;
    }
    return w;
}
template <typename T> static Work selection(std::vector<T> &v) {
    Work w;
    for (std::size_t i = 0; i + 1 < v.size(); ++i) {
        std::size_t least = i;
        for (std::size_t j = i + 1; j < v.size(); ++j) { ++w.compares; if (v[j] < v[least]) least = j; }
        if (least != i) { std::swap(v[i], v[least]); ++w.moves; }
    }
    return w;
}
template <typename T> static Work shell_from(std::vector<T> &v, std::size_t gap) {
    Work w;
    for (; gap > 0; gap /= 2) {
        for (std::size_t i = gap; i < v.size(); ++i) {
            T x = std::move(v[i]);
            std::size_t j = i;
            for (; j >= gap; j -= gap) {
                ++w.compares;
                if (!(x < v[j - gap])) break;
                v[j] = std::move(v[j - gap]);
                ++w.moves;
            }
            v[j] = std::move(x);
        }
    }
    return w;
}
template <typename T> static Work insertion(std::vector<T> &v) { return shell_from(v, 1); }
template <typename T> static Work shell(std::vector<T> &v) { return shell_from(v, v.size() / 2); }
int main() {
    const std::vector<int> start{ 29, 10, 14, 37, 13, 5, 29, 41, 0, -8 };
    struct Method { const char *name; Work (*sort)(std::vector<int> &); };
    const Method methods[] = { { "bubble", bubble<int> }, { "selection", selection }, { "insertion", insertion }, { "shell", shell } };
    for (const Method &m : methods) {
        std::vector<int> v = start;
        auto [compares, moves] = m.sort(v);
        std::printf("%-10s", m.name);
        for (int x : v) std::printf(" %d", x);
        Work again = m.sort(v);
        std::printf(" | %d %d | sorted: %d %d\n", compares, moves, again.compares, again.moves);
    }
    std::vector<double> d{ 2.5, -1.5, 0.25 };
    insertion(d);
    std::printf("%.2f %.2f %.2f\n", d[0], d[1], d[2]);
    return 0;
}
`,
    }),
    dsa({
        id: "d_merge_sort", title: "D32: Merge sort, top-down and bottom-up, counting inversions",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>
template <typename It> static long long merge_sort(It first, It last) {
    auto n = std::distance(first, last);
    if (n < 2) return 0;
    It middle = std::next(first, n / 2);
    long long inversions = merge_sort(first, middle) + merge_sort(middle, last);
    std::vector<typename std::iterator_traits<It>::value_type> out;
    out.reserve(n);
    It a = first, b = middle;
    while (a != middle && b != last) {
        if (*b < *a) { inversions += middle - a; out.push_back(std::move(*b++)); }
        else out.push_back(std::move(*a++));
    }
    std::move(a, middle, std::back_inserter(out));
    std::move(b, last, std::back_inserter(out));
    std::move(out.begin(), out.end(), first);
    return inversions;
}
static void bottom_up(std::vector<int> &v) {
    std::vector<int> out(v.size());
    for (std::size_t width = 1; width < v.size(); width *= 2) {
        for (std::size_t i = 0; i < v.size(); i += 2 * width) {
            std::size_t middle = std::min(i + width, v.size()), end = std::min(i + 2 * width, v.size());
            std::merge(v.begin() + i, v.begin() + middle, v.begin() + middle, v.begin() + end, out.begin() + i);
        }
        v.swap(out);
    }
}
int main() {
    std::vector<int> v{ 38, 27, 43, 3, 9, 82, 10 }, w = v;
    long long inversions = merge_sort(v.begin(), v.end());
    bottom_up(w);
    for (int x : v) std::printf("%d ", x);
    std::printf("| %lld inversions, same %d\n", inversions, v == w);
    std::string words[] = { "pear", "fig", "apple", "date", "cherry" };
    inversions = merge_sort(std::begin(words), std::end(words));
    for (const std::string &s : words) std::printf("%s ", s.c_str());
    std::printf("| %lld\n", inversions);
    std::vector<int> falling;
    for (int i = 2000; i > 0; --i) falling.push_back(i);
    inversions = merge_sort(falling.begin(), falling.end());
    std::printf("%lld %d\n", inversions, std::is_sorted(falling.begin(), falling.end()));
    return 0;
}
`,
    }),
    dsa({
        id: "d_quick_sort", title: "D33: Quicksort in two partition styles, and quickselect",
        code: c`#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>
static int lomuto(std::vector<int> &v, int low, int high) {
    int pivot = v[high], at = low;
    for (int i = low; i < high; ++i) if (v[i] < pivot) std::swap(v[i], v[at++]);
    std::swap(v[at], v[high]);
    return at;
}
static void quick_lomuto(std::vector<int> &v, int low, int high) {
    if (low >= high) return;
    int p = lomuto(v, low, high);
    quick_lomuto(v, low, p - 1);
    quick_lomuto(v, p + 1, high);
}
static void quick_hoare(std::vector<int> &v, int low, int high) {
    while (low < high) {
        int pivot = v[low + (high - low) / 2], i = low - 1, j = high + 1;
        for (;;) {
            do ++i; while (v[i] < pivot);
            do --j; while (v[j] > pivot);
            if (i >= j) break;
            std::swap(v[i], v[j]);
        }
        if (j - low < high - j) { quick_hoare(v, low, j); low = j + 1; }
        else { quick_hoare(v, j + 1, high); high = j; }
    }
}
static int kth(std::vector<int> v, int k) {
    int low = 0, high = (int)v.size() - 1;
    for (;;) {
        int p = lomuto(v, low, high);
        if (p == k) return v[p];
        if (k < p) high = p - 1; else low = p + 1;
    }
}
int main() {
    const std::vector<int> start{ 24, 8, 42, 75, 29, 77, 38, 57, 8, 1 };
    std::vector<int> a = start, b = start;
    quick_lomuto(a, 0, (int)a.size() - 1);
    quick_hoare(b, 0, (int)b.size() - 1);
    for (int x : a) std::printf("%d ", x);
    std::printf("| %d\n", a == b);
    for (int k = 0; k < (int)start.size(); ++k) std::printf("%d ", kth(start, k));
    std::printf("\n");
    std::vector<int> many(20000);
    unsigned x = 5;
    for (int &m : many) { x = x * 1664525u + 1013904223u; m = (int)(x >> 16); }
    std::vector<int> copy = many;
    quick_hoare(many, 0, (int)many.size() - 1);
    std::sort(copy.begin(), copy.end());
    std::printf("%d\n", many == copy);
    return 0;
}
`,
    }),
    dsa({
        id: "d_linear_sorts", status: "limitation", title: "D34: Counting, radix and bucket sort",
        note: "<list> is not complete yet",
        code: c`#include <algorithm>
#include <array>
#include <cstdio>
#include <list>
#include <queue>
#include <vector>
static std::vector<int> counting(const std::vector<int> &v) {
    if (v.empty()) return {};
    auto [low, high] = std::minmax_element(v.begin(), v.end());
    int base = *low;
    std::vector<int> count(*high - base + 1), out;
    for (int x : v) ++count[x - base];
    for (std::size_t i = 0; i < count.size(); ++i) out.insert(out.end(), count[i], (int)i + base);
    return out;
}
static void radix(std::vector<unsigned> &v) {
    std::array<std::queue<unsigned>, 10> digits;
    for (unsigned place = 1, more = 1; more; place *= 10) {
        more = 0;
        for (unsigned x : v) { digits[x / place % 10].push(x); more |= x / place >= 10; }
        std::size_t at = 0;
        for (auto &q : digits) for (; !q.empty(); q.pop()) v[at++] = q.front();
    }
}
static void bucket(std::vector<double> &v) {
    std::vector<std::list<double>> buckets(v.size());
    for (double x : v) buckets[(std::size_t)(x * v.size())].push_back(x);
    std::size_t at = 0;
    for (auto &b : buckets) { b.sort(); for (double x : b) v[at++] = x; }
}
int main() {
    for (int x : counting({ 4, -2, 2, 8, 3, 3, 1, -2 })) std::printf("%d ", x);
    std::printf("| %d\n", (int)counting({}).size());
    std::vector<unsigned> r{ 170, 45, 75, 90, 802, 24, 2, 66, 1000000 };
    radix(r);
    for (unsigned x : r) std::printf("%u ", x);
    std::printf("\n");
    std::vector<double> d{ 0.78, 0.17, 0.39, 0.26, 0.72, 0.94, 0.21, 0.12, 0.23, 0.68 };
    bucket(d);
    for (double x : d) std::printf("%.2f ", x);
    std::printf("\n");
    return 0;
}
`,
    }),
    dsa({
        id: "d_sort_records", status: "limitation", title: "D35: Sorting records by several keys with std::sort and tuples",
        note: "<tuple> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>
struct Employee { std::string name, team; int age; double pay; };
int main() {
    std::vector<Employee> staff{ { "Ife", "ops", 31, 410.5 }, { "Bola", "dev", 25, 520.0 }, { "Chi", "dev", 41, 700.25 },
                                 { "Dayo", "ops", 31, 390.0 }, { "Emeka", "dev", 25, 505.0 } };
    auto show = [&staff](const char *by) {
        std::printf("%-12s", by);
        for (const Employee &e : staff) std::printf(" %s", e.name.c_str());
        std::printf("\n");
    };
    std::sort(staff.begin(), staff.end(), [](const auto &a, const auto &b) { return a.name < b.name; });
    show("name");
    std::stable_sort(staff.begin(), staff.end(), [](const auto &a, const auto &b) { return a.age < b.age; });
    show("age");
    std::sort(staff.begin(), staff.end(), [](const auto &a, const auto &b) {
        return std::tie(a.team, b.pay) < std::tie(b.team, a.pay);
    });
    show("team, -pay");
    std::map<std::string, std::function<bool(const Employee &, const Employee &)>> orders{
        { "pay", [](const Employee &a, const Employee &b) { return a.pay < b.pay; } },
        { "name length", [](const Employee &a, const Employee &b) {
             return std::make_tuple(a.name.size(), a.name) < std::make_tuple(b.name.size(), b.name); } },
    };
    for (const auto &[name, before] : orders) {
        std::sort(staff.begin(), staff.end(), before);
        show(name.c_str());
    }
    std::map<std::string, std::tuple<int, double>> teams;
    for (const Employee &e : staff) {
        auto &[people, pay] = teams[e.team];
        ++people;
        pay += e.pay;
    }
    for (const auto &[team, total] : teams) std::printf("%s %d %.2f\n", team.c_str(), std::get<0>(total), std::get<1>(total));
    return 0;
}
`,
    }),
    dsa({
        id: "d_binary_search", title: "D36: Binary search: bounds, rotated arrays and searching for an answer",
        code: c`#include <algorithm>
#include <cstdio>
#include <vector>
static int lower(const std::vector<int> &v, int x) {
    int low = 0, high = (int)v.size();
    while (low < high) {
        int middle = low + (high - low) / 2;
        if (v[middle] < x) low = middle + 1; else high = middle;
    }
    return low;
}
static int find_rotated(const std::vector<int> &v, int x) {
    int low = 0, high = (int)v.size() - 1;
    while (low <= high) {
        int middle = (low + high) / 2;
        if (v[middle] == x) return middle;
        if (v[low] <= v[middle]) {
            if (v[low] <= x && x < v[middle]) high = middle - 1; else low = middle + 1;
        } else {
            if (v[middle] < x && x <= v[high]) low = middle + 1; else high = middle - 1;
        }
    }
    return -1;
}
template <typename Test> static long long first_true(long long low, long long high, Test test) {
    while (low < high) {
        long long middle = low + (high - low) / 2;
        if (test(middle)) high = middle; else low = middle + 1;
    }
    return low;
}
int main() {
    std::vector<int> v{ 1, 3, 3, 3, 5, 8, 13, 21 };
    for (int x : { 0, 1, 3, 4, 21, 22 }) {
        int at = lower(v, x);
        auto [from, to] = std::equal_range(v.begin(), v.end(), x);
        std::printf("%d: %d %d %d %d\n", x, at, (int)(from - v.begin()), (int)(to - from), std::binary_search(v.begin(), v.end(), x));
    }
    std::vector<int> turned{ 15, 18, 22, 2, 3, 6, 12 };
    for (int x : { 15, 2, 12, 7 }) std::printf("%d ", find_rotated(turned, x));
    std::printf("\n%lld\n", first_true(0, 3000000000LL, [](long long r) { return r * r >= 1000000000000LL; }));
    std::vector<int> loads{ 7, 2, 5, 10, 8 };
    std::printf("%lld\n", first_true(10, 32, [&loads](long long limit) {
        int parts = 1;
        long long sum = 0;
        for (int x : loads) { if (sum + x > limit) { ++parts; sum = 0; } sum += x; }
        return parts <= 2;
    }));
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Backtracking and dynamic programming
    dsa({
        id: "d_n_queens", title: "D37: N-queens by backtracking",
        code: c`#include <cstdio>
#include <string>
#include <vector>
class Queens {
    int n;
    std::vector<int> row_of;
    std::vector<bool> column, rising, falling;
    void place(int row) {
        if (row == n) {
            if (solutions++ == 0) first = row_of;
            return;
        }
        for (int c = 0; c < n; ++c) {
            if (column[c] || rising[row + c] || falling[row - c + n]) continue;
            column[c] = rising[row + c] = falling[row - c + n] = true;
            row_of[row] = c;
            place(row + 1);
            column[c] = rising[row + c] = falling[row - c + n] = false;
        }
    }
public:
    int solutions = 0;
    std::vector<int> first;
    explicit Queens(int size) : n(size), row_of(size), column(size), rising(2 * size), falling(2 * size + 1) { place(0); }
};
int main() {
    for (int n = 1; n <= 8; ++n) std::printf("%d ", Queens(n).solutions);
    std::printf("\n");
    Queens q(6);
    for (int c : q.first) {
        std::string line(6, '.');
        line[c] = 'Q';
        std::printf("%s\n", line.c_str());
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_permutations_subsets", status: "limitation", title: "D38: Permutations, subsets and sums by backtracking",
        note: "<set> is not complete yet",
        code: c`#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>
static void permute(std::string &s, std::size_t at, std::vector<std::string> &out) {
    if (at == s.size()) { out.push_back(s); return; }
    std::set<char> tried;
    for (std::size_t i = at; i < s.size(); ++i) {
        if (!tried.insert(s[i]).second) continue;
        std::swap(s[at], s[i]);
        permute(s, at + 1, out);
        std::swap(s[at], s[i]);
    }
}
static void subsets(const std::vector<int> &v, std::size_t at, std::vector<int> &chosen, std::set<std::vector<int>> &out) {
    if (at == v.size()) { out.insert(chosen); return; }
    subsets(v, at + 1, chosen, out);
    chosen.push_back(v[at]);
    subsets(v, at + 1, chosen, out);
    chosen.pop_back();
}
static int sums(const std::vector<int> &v, std::size_t at, int left, std::vector<int> &chosen) {
    if (left == 0) {
        std::printf("(");
        for (int x : chosen) std::printf(" %d", x);
        std::printf(" ) ");
        return 1;
    }
    int found = 0;
    for (; at < v.size() && v[at] <= left; ++at) {
        chosen.push_back(v[at]);
        found += sums(v, at, left - v[at], chosen);
        chosen.pop_back();
    }
    return found;
}
int main() {
    std::string s = "aabc";
    std::vector<std::string> all, checked;
    permute(s, 0, all);
    std::sort(all.begin(), all.end());
    do checked.push_back(s); while (std::next_permutation(s.begin(), s.end()));
    for (const std::string &p : all) std::printf("%s ", p.c_str());
    std::printf("%d\n", all == checked);
    std::vector<int> chosen;
    std::set<std::vector<int>> sets;
    subsets({ 1, 2, 2 }, 0, chosen, sets);
    for (const auto &set : sets) {
        std::printf("{");
        for (int x : set) std::printf("%d", x);
        std::printf("} ");
    }
    std::printf("\n");
    int found = sums({ 2, 3, 5, 6 }, 0, 11, chosen);
    std::printf("= %d\n", found);
    return 0;
}
`,
    }),
    dsa({
        id: "d_knapsack", title: "D39: Knapsack: which items, one row, and repeated items",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
struct Item { std::string name; int weight, value; };
int main() {
    const std::vector<Item> items{ { "map", 9, 150 }, { "water", 153, 200 }, { "cheese", 23, 30 }, { "camera", 32, 30 },
                                   { "towel", 18, 12 }, { "jacket", 43, 75 }, { "book", 30, 10 }, { "compass", 13, 35 } };
    const int room = 220, n = (int)items.size();
    std::vector<std::vector<int>> best(n + 1, std::vector<int>(room + 1));
    for (int i = 1; i <= n; ++i) {
        const auto &[name, weight, value] = items[i - 1];
        for (int w = 0; w <= room; ++w) {
            best[i][w] = best[i - 1][w];
            if (weight <= w) best[i][w] = std::max(best[i][w], best[i - 1][w - weight] + value);
        }
    }
    int left = room;
    for (int i = n; i > 0; --i) {
        if (best[i][left] == best[i - 1][left]) continue;
        std::printf("%s ", items[i - 1].name.c_str());
        left -= items[i - 1].weight;
    }
    std::vector<int> once(room + 1), often(room + 1);
    for (const Item &item : items) {
        for (int w = room; w >= item.weight; --w) once[w] = std::max(once[w], once[w - item.weight] + item.value);
        for (int w = item.weight; w <= room; ++w) often[w] = std::max(often[w], often[w - item.weight] + item.value);
    }
    std::printf("= %d %d, %d left, repeated %d\n", best[n][room], once[room], left, often[room]);
    return 0;
}
`,
    }),
    dsa({
        id: "d_common_subsequence", title: "D40: Longest common and longest increasing subsequence",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
static std::string common(const std::string &a, const std::string &b) {
    std::vector<std::vector<int>> length(a.size() + 1, std::vector<int>(b.size() + 1, 0));
    for (std::size_t i = 1; i <= a.size(); ++i)
        for (std::size_t j = 1; j <= b.size(); ++j)
            length[i][j] = a[i - 1] == b[j - 1] ? length[i - 1][j - 1] + 1 : std::max(length[i - 1][j], length[i][j - 1]);
    std::string out;
    for (std::size_t i = a.size(), j = b.size(); i && j;) {
        if (a[i - 1] == b[j - 1]) { out += a[i - 1]; --i; --j; }
        else if (length[i - 1][j] >= length[i][j - 1]) --i;
        else --j;
    }
    std::reverse(out.begin(), out.end());
    return out;
}
static std::vector<int> increasing(const std::vector<int> &v) {
    std::vector<int> ends, end_at, before(v.size(), -1);
    for (int i = 0; i < (int)v.size(); ++i) {
        auto at = std::lower_bound(ends.begin(), ends.end(), v[i]) - ends.begin();
        if (at == (int)ends.size()) { ends.push_back(v[i]); end_at.push_back(i); }
        else { ends[at] = v[i]; end_at[at] = i; }
        if (at > 0) before[i] = end_at[at - 1];
    }
    std::vector<int> out;
    for (int i = end_at.empty() ? -1 : end_at.back(); i >= 0; i = before[i]) out.insert(out.begin(), v[i]);
    return out;
}
int main() {
    std::printf("[%s] [%s] [%s]\n", common("AGGTABQ", "GXTXAYB").c_str(), common("abc", "xyz").c_str(),
                common("the quick brown fox", "she thinks quietly of box").c_str());
    for (int x : increasing({ 10, 9, 2, 5, 3, 7, 101, 18, 4, 20 })) std::printf("%d ", x);
    std::printf("| %d\n", (int)increasing({}).size());
    return 0;
}
`,
    }),
    dsa({
        id: "d_edit_distance", title: "D41: Edit distance with the list of edits",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
static int distance(std::string_view a, std::string_view b, std::vector<std::string> &edits) {
    std::vector<std::vector<int>> cost(a.size() + 1, std::vector<int>(b.size() + 1));
    for (std::size_t i = 0; i <= a.size(); ++i) cost[i][0] = (int)i;
    for (std::size_t j = 0; j <= b.size(); ++j) cost[0][j] = (int)j;
    for (std::size_t i = 1; i <= a.size(); ++i)
        for (std::size_t j = 1; j <= b.size(); ++j)
            cost[i][j] = std::min({ cost[i - 1][j] + 1, cost[i][j - 1] + 1, cost[i - 1][j - 1] + (a[i - 1] != b[j - 1]) });
    std::size_t i = a.size(), j = b.size();
    while (i || j) {
        if (i && j && cost[i][j] == cost[i - 1][j - 1] + (a[i - 1] != b[j - 1])) {
            --i;
            --j;
            if (a[i] != b[j]) edits.push_back(std::string("change ") + a[i] + " to " + b[j]);
        } else if (i && cost[i][j] == cost[i - 1][j] + 1) {
            edits.push_back(std::string("remove ") + a[--i]);
        } else {
            edits.push_back(std::string("add ") + b[--j]);
        }
    }
    std::reverse(edits.begin(), edits.end());
    return cost[a.size()][b.size()];
}
int main() {
    const char *pairs[][2] = { { "kitten", "sitting" }, { "sunday", "saturday" }, { "", "abc" }, { "same", "same" } };
    for (const auto &p : pairs) {
        std::vector<std::string> edits;
        int d = distance(p[0], p[1], edits);
        std::printf("%s > %s: %d", p[0], p[1], d);
        for (const std::string &e : edits) std::printf(", %s", e.c_str());
        std::printf("\n");
    }
    return 0;
}
`,
    }),
    dsa({
        id: "d_coin_change", title: "D42: Coin change: fewest coins, number of ways, and greedy",
        code: c`#include <algorithm>
#include <climits>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <vector>
static std::optional<std::map<int, int>> fewest(const std::vector<int> &coins, int amount) {
    std::vector<int> need(amount + 1, INT_MAX), last(amount + 1);
    need[0] = 0;
    for (int a = 1; a <= amount; ++a)
        for (int c : coins)
            if (c <= a && need[a - c] != INT_MAX && need[a - c] + 1 < need[a]) { need[a] = need[a - c] + 1; last[a] = c; }
    if (need[amount] == INT_MAX) return std::nullopt;
    std::map<int, int> used;
    for (int a = amount; a > 0; a -= last[a]) ++used[last[a]];
    return used;
}
static long long ways(const std::vector<int> &coins, int amount) {
    std::vector<long long> count(amount + 1);
    count[0] = 1;
    for (int c : coins) for (int a = c; a <= amount; ++a) count[a] += count[a - c];
    return count[amount];
}
static int greedy(std::vector<int> coins, int amount) {
    std::sort(coins.begin(), coins.end(), std::greater<int>());
    int used = 0;
    for (int c : coins) { used += amount / c; amount %= c; }
    return amount == 0 ? used : -1;
}
int main() {
    struct { std::vector<int> coins; int amount; } cases[] = { { { 1, 5, 10, 25 }, 63 }, { { 1, 3, 4 }, 6 }, { { 5, 10 }, 3 }, { { 2, 7 }, 0 } };
    for (const auto &[coins, amount] : cases) {
        std::printf("%d:", amount);
        if (auto used = fewest(coins, amount)) for (auto [coin, n] : *used) std::printf(" %dx%d", n, coin);
        else std::printf(" impossible");
        std::printf(" | %lld ways, greedy %d\n", ways(coins, amount), greedy(coins, amount));
    }
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Strings and combined structures
    dsa({
        id: "d_trie", status: "limitation", title: "D43: Trie with completion and removal",
        note: "<map> is not complete yet",
        code: c`#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>
class Trie {
    struct Node { std::map<char, std::unique_ptr<Node>> next; bool word = false; };
    Node root;
    static void collect(const Node &n, std::string &prefix, std::vector<std::string> &out) {
        if (n.word) out.push_back(prefix);
        for (const auto &[ch, child] : n.next) {
            prefix.push_back(ch);
            collect(*child, prefix, out);
            prefix.pop_back();
        }
    }
    static bool erase(Node &n, const std::string &word, std::size_t at) {
        if (at == word.size()) {
            n.word = false;
        } else {
            auto child = n.next.find(word[at]);
            if (child != n.next.end() && erase(*child->second, word, at + 1)) n.next.erase(child);
        }
        return !n.word && n.next.empty();
    }
    static int nodes(const Node &n) { int total = 1; for (const auto &entry : n.next) total += nodes(*entry.second); return total; }
public:
    void insert(const std::string &word) {
        Node *at = &root;
        for (char ch : word) {
            auto &child = at->next[ch];
            if (!child) child = std::make_unique<Node>();
            at = child.get();
        }
        at->word = true;
    }
    std::vector<std::string> complete(std::string prefix) const {
        const Node *at = &root;
        std::vector<std::string> out;
        for (char ch : prefix) {
            auto child = at->next.find(ch);
            if (child == at->next.end()) return out;
            at = child->second.get();
        }
        collect(*at, prefix, out);
        return out;
    }
    void erase(const std::string &word) { erase(root, word, 0); }
    int size() const { return nodes(root); }
};
int main() {
    Trie t;
    for (const char *w : { "car", "card", "care", "cat", "dog", "do", "a" }) t.insert(w);
    for (const char *prefix : { "car", "d", "x", "" }) {
        std::printf("'%s':", prefix);
        for (const std::string &w : t.complete(prefix)) std::printf(" %s", w.c_str());
        std::printf("\n");
    }
    std::printf("%d nodes", t.size());
    for (const char *w : { "card", "do", "dog", "zebra" }) { t.erase(w); std::printf(", %d", t.size()); }
    std::printf(", %d words left\n", (int)t.complete("").size());
    return 0;
}
`,
    }),
    dsa({
        id: "d_string_matching", title: "D44: Text search: simple, Knuth-Morris-Pratt and Rabin-Karp",
        code: c`#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>
using Hits = std::vector<int>;
static Hits simple(const std::string &text, const std::string &word) {
    Hits out;
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) out.push_back((int)at);
    return out;
}
static std::vector<int> borders(const std::string &word) {
    std::vector<int> b(word.size());
    for (int i = 1, k = 0; i < (int)word.size(); ++i) {
        while (k > 0 && word[i] != word[k]) k = b[k - 1];
        if (word[i] == word[k]) ++k;
        b[i] = k;
    }
    return b;
}
static Hits kmp(const std::string &text, const std::string &word) {
    Hits out;
    std::vector<int> b = borders(word);
    for (int i = 0, k = 0; i < (int)text.size(); ++i) {
        while (k > 0 && text[i] != word[k]) k = b[k - 1];
        if (text[i] == word[k]) ++k;
        if (k == (int)word.size()) { out.push_back(i - k + 1); k = b[k - 1]; }
    }
    return out;
}
static Hits rabin_karp(const std::string &text, const std::string &word) {
    const long long base = 256, prime = 1000003;
    Hits out;
    std::size_t m = word.size();
    if (m > text.size()) return out;
    long long want = 0, have = 0, high = 1;
    for (std::size_t i = 0; i < m; ++i) {
        want = (want * base + (unsigned char)word[i]) % prime;
        have = (have * base + (unsigned char)text[i]) % prime;
        if (i) high = high * base % prime;
    }
    for (std::size_t i = 0;; ++i) {
        if (want == have && text.compare(i, m, word) == 0) out.push_back((int)i);
        if (i + m >= text.size()) return out;
        have = ((have - (unsigned char)text[i] * high % prime + prime) * base + (unsigned char)text[i + m]) % prime;
    }
}
int main() {
    std::vector<std::pair<const char *, std::function<Hits(const std::string &, const std::string &)>>> methods{
        { "simple", simple }, { "kmp", kmp }, { "rabin-karp", rabin_karp } };
    const char *cases[][2] = { { "abracadabra abra", "abra" }, { "aaaaaa", "aaa" }, { "short", "much longer" }, { "ABABDABACDABABCABAB", "ABABCABAB" } };
    for (const auto &[text, word] : cases) {
        std::printf("%s in %s\n", word, text);
        for (const auto &[name, search] : methods) {
            std::printf("  %-10s", name);
            for (int at : search(text, word)) std::printf(" %d", at);
            std::printf("\n");
        }
    }
    for (int b : borders("ABABCABAB")) std::printf("%d ", b);
    std::printf("\n");
    return 0;
}
`,
    }),
    dsa({
        id: "d_lru_cache", status: "limitation", title: "D45: Least-recently-used cache with std::list and std::unordered_map",
        note: "<list> and <unordered_map> are not complete yet",
        code: c`#include <cstdio>
#include <list>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
template <typename K, typename V> class Cache {
    using Items = std::list<std::pair<K, V>>;
    std::size_t limit;
    Items items;
    std::unordered_map<K, typename Items::iterator> where;
public:
    explicit Cache(std::size_t n) : limit(n) {}
    std::optional<V> get(const K &key) {
        auto found = where.find(key);
        if (found == where.end()) return {};
        items.splice(items.begin(), items, found->second);
        return found->second->second;
    }
    void put(const K &key, V value) {
        if (auto found = where.find(key); found != where.end()) {
            found->second->second = std::move(value);
            items.splice(items.begin(), items, found->second);
            return;
        }
        if (items.size() == limit) {
            std::printf("drop %d ", items.back().first);
            where.erase(items.back().first);
            items.pop_back();
        }
        items.emplace_front(key, std::move(value));
        where[key] = items.begin();
    }
    void print() const {
        for (const auto &[key, value] : items) std::printf("%d=%s ", key, value.c_str());
        std::printf("(%d)\n", (int)where.size());
    }
};
int main() {
    Cache<int, std::string> cache(3);
    cache.put(1, "one");
    cache.put(2, "two");
    cache.put(3, "three");
    cache.print();
    std::printf("%s %s\n", cache.get(1).value_or("none").c_str(), cache.get(9).value_or("none").c_str());
    cache.put(4, "four");
    cache.print();
    cache.put(3, "THREE");
    cache.put(5, "five");
    cache.print();
    std::printf("%d %d\n", cache.get(1).has_value(), cache.get(3).has_value());
    return 0;
}
`,
    }),
    dsa({
        id: "d_expression_tree", status: "limitation", title: "D46: Expression tree with std::variant: evaluate, differentiate and print",
        note: "<variant> is not complete yet",
        code: c`#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <variant>
struct Binary;
using Expr = std::variant<double, std::string, std::shared_ptr<Binary>>;
struct Binary { char op; Expr left, right; };
static Expr make(char op, Expr a, Expr b) {
    const double *x = std::get_if<double>(&a), *y = std::get_if<double>(&b);
    if (x && y) return op == '+' ? *x + *y : *x * *y;
    if (op == '*' && ((x && *x == 0) || (y && *y == 0))) return 0.0;
    if (op == '*' && x && *x == 1) return b;
    if (op == '*' && y && *y == 1) return a;
    if (op == '+' && x && *x == 0) return b;
    if (op == '+' && y && *y == 0) return a;
    return std::make_shared<Binary>(Binary{ op, a, b });
}
static double evaluate(const Expr &e, const std::map<std::string, double> &names) {
    return std::visit([&names](const auto &v) -> double {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, double>) return v;
        else if constexpr (std::is_same_v<T, std::string>) return names.at(v);
        else {
            double a = evaluate(v->left, names), b = evaluate(v->right, names);
            return v->op == '+' ? a + b : a * b;
        }
    }, e);
}
struct Derivative {
    std::string by;
    Expr operator()(double) const { return 0.0; }
    Expr operator()(const std::string &name) const { return name == by ? 1.0 : 0.0; }
    Expr operator()(const std::shared_ptr<Binary> &n) const {
        Expr a = std::visit(*this, n->left), b = std::visit(*this, n->right);
        if (n->op == '+') return make('+', a, b);
        return make('+', make('*', a, n->right), make('*', n->left, b));
    }
};
static std::string text(const Expr &e) {
    if (std::holds_alternative<double>(e)) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%g", std::get<double>(e));
        return buffer;
    }
    if (e.index() == 1) return std::get<1>(e);
    const Binary &n = *std::get<std::shared_ptr<Binary>>(e);
    return "(" + text(n.left) + " " + n.op + " " + text(n.right) + ")";
}
int main() {
    Expr x = std::string("x"), y = std::string("y");
    Expr e = make('+', make('*', make('*', 3.0, x), x), make('+', make('*', x, y), make('+', 2.0, 5.0)));
    std::map<std::string, double> at{ { "x", 2 }, { "y", -1.5 } };
    std::printf("%s = %g\n", text(e).c_str(), evaluate(e, at));
    for (const char *name : { "x", "y", "z" }) {
        Expr d = std::visit(Derivative{ name }, e);
        std::printf("d/d%s = %s = %g\n", name, text(d).c_str(), evaluate(d, at));
    }
    return 0;
}
`,
    }),
];
