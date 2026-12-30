# catenae reference {#mainpage}

What each public header promises, read from the headers themselves. Each contract point is a
requirement with an identifier, in a document of `requirements/`, and each header and contract
page links its requirements to their entries on the
[requirements' own pages](../requirements/index.html), with the tests that pin them and their
results.

The contracts a type of yours meets, their members documented once:

- @ref stage_contract
- @ref chain_contract
- @ref control_contract, what a stage with a control declares, the call that carries it, and events
- @ref junction_contract
- @ref mailbox_contract
- @ref exchange_contract, a design that views a table, and the word that an earlier table is free
- @ref queue_contract, every item in order from one thread to another
- @ref analyzer_contract
- @ref generator_contract
- @ref c_abi_contract, how something that is not C++ runs a chain
- @ref outside_contract, what the build offers a library of stages written on catenae

How they are written down is @ref conventions, in the words of the @ref glossary. What the
library assumes of its integrator is the register of @ref assumptions, and what knowingly
departs from the rules it is written to is the @ref deviations.

The guide, which explains why the library is shaped this way and how to use it, is at the
[top of this site](../index.html).
