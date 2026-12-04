# FlipLock

Fliplock is a Flipper zero application that allows users to generate and manage login credentials. It's goal is to provide a user-friendly interface for creating strong credentials, storing them safely, and retrieving them when needed.

This app effectively works as a virtual password notebook on your flipper zero and is meant to operate as such. The goal was to create an easy-to-use application for people who just want to generate and manage their login credentials and don't care too much about not having secure ways of encrypting the data on the SD card, which takes a significant amount of overhead.

There may be plans to improve security in the cases where your flipper zero gets stolen or the SD card is compromised, but in all honesty, if you're looking for those kind of features, there are much better apps available for the flipper zero to do so (if your flipper can handle them).

## Key Features

### Organizing

This app has a custom folder system that allows users to organize their credentials into different categories, making it easier to manage and retrieve them when needed.

### Editing

This app is made for easy editing of credentials, allowing users to update their login information as needed.

### Random Generation

Using flipper's true random number generator, you are able to quickly and effectively generate strong passwords for all your accounts. You can even edit generation results manually if you're not happy with them.

Since this app uses the Momentum flipper firmware text_input module, all keyboard characters are supported for both passwords and usernames. This means you won't have to worry about the app being unable to satisfy the constraints of certain websites or software.

You can even randomly generate usernames ... if your into that kind of thing. For now this isn't a very useful feature as it just uses the same algorithm as the password generator. This will be improved in the future so that it follows more conventional username standards.

#### Planned Improvements

The randomizer currently doesn't let you select the length of your random passwords (or usernames). For now that works just fine for my purposes, but that will be changed soon as that seems like a pretty basic feature.

### Injection

Using the flipper's badusb functionality, you can have the app autotype your credentials! Making it even easier to login to all of your accounts.

## Current TODOS

- [ ] Implement variable random password lengths and methods of setting those lengths
- [ ] Make custom icons for unique app art
- [ ] Find a way to make viewing easier for longer passwords
- [ ] Make or use a better username randomizing algorithm
- [ ] Fix the fact that you can't toggle between capital and lowercase letters in any of the text input fields
- [ ] Allow for moving and rearranging password files and folders (instead of having to delete and recreate them)




