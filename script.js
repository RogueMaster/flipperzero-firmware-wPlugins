function reset_local_storage()
{
    localStorage.clear();
}

function ask_name()
{
    let user_name = localStorage.getItem("user_name");

    if (user_name == null)
    {
        document.getElementById("my_text").innerHTML = "What is your name?<br>";
        let user_input = document.getElementById("choice_field").value;
        if (user_input.length > 0)
        {
            localStorage.setItem("user_name", user_input);
            localStorage.setItem("death_level", user_input + ", YOU LOSE!<br>THE END!");
            localStorage.setItem("victory_level", user_input + ", YOU WIN!<br>THE END!");
        }
    }
    
    else
    {
        volor_savanna_original();
    }
}

function volor_savanna_original()
{
    let character = localStorage.getItem("character");
    
    if (character == null)
    {
        document.getElementById("my_text").innerHTML = "Welcome to Volor Savanna!<br>You are a member of an African Tribe!<br>Who do you want to be?<br><br>1- Hunter<br>2- Warrior<br>3- Crafter<br>4- Farmer<br>5- Medicine Person<br>e- exit<br>";
        let user_input = document.getElementById("choice_field").value;
        if (user_input.length > 0)
        {
            localStorage.setItem("character", user_input);
        }
    }

    else
    {
        if (character == "1")
        {
            hunter();
        }

        if (character == "2")
        {
            warrior();
        }

        if (character == "3")
        {
            crafter();
        }

        if (character == "4")
        {
            farmer();
        }

        if (character == "5")
        {
            medicine_person();
        }

        if (character == "the_mighty_lion")
        {
            the_mighty_lion()
        }

        if (character == "the_mighty_terrain")
        {
            the_mighty_lion_terrain()
        }
    }
}

function hunter()
{
    let rand = Math.floor(Math.random() * 2 ) + 1;

    let user_name = localStorage.getItem("user_name");
    let death_level = localStorage.getItem("death_level");
    let victory_level = localStorage.getItem("victory_level");
    let choice = localStorage.getItem("choice");
    let idx = localStorage.getItem("idx");
    
    if (choice == null)
    {
        document.getElementById("my_text").innerHTML = "You have chosen to be a hunter!<br>Do you want to go hunt or stay put?<br><br>1- Hunt; 2- Stay put<br>Make your choice " + user_name + ":<br>";
        let user_input = document.getElementById("choice_field").value;
        if (user_input.length > 0)
        {
            localStorage.setItem("idx", "hunter_1");
            localStorage.setItem("choice", user_input);
        }
    }

    else
    {
        if (choice.length > 0)
        {
            if (idx == "hunter_1" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go hunt!<br>You have gone hunting.<br>You didn't find any food.<br>You return to your village.<br>Luckily, the farmer has enough crops to last your tribe a week.<br>Do you want to go hunt right away to make up lost time or do you choose to go eat?<br><br>1- Hunt; 2- Eat<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_2");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_1" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to stay put.<br>Unfortunately, your whole village parishes from hunger.<br>" + death_level;
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_2" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go hunt!<br>You go on a successful hunt that should last your tribe a month.<br>However, you are very tired and because you didn't eat, you have become very sick with malnutrition.<br>Unluckily for you, the tribe's medicine woman is very busy and has a lot of patients to take care of first.<br>Do you wish to wait for her or tough it out?<br><br>1- Wait for her; 2- Tough it out<br>Make your choice " + user_name + ":<br>"
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_3");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_2" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to eat.<br>You are fully fueled with energy.<br>Do you want to go hunting or play a game with the rest of your tribe?<br><br>1- Hunt; 2- Play a game with the rest of my tribe<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_4");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_3" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to wait for her.<br>Because you have chosen to wait for her patiently, she attends to you in a matter of a couple days.<br>You are better in a week.<br>Some white men have come to your tribe.<br>They're asking to trade you guns for some of your tribe's animal pelts.<br>Do you trade them pelts for guns?<br><br>1- Trade; 2- Not trade<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_5");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_3" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to tough it out.<br>Unfortunately, because of this, you die from malnutrition.<br>" + death_level;
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_4" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to hunt.<br>You have found a bunch of zebras to eat.<br>Some white men are willing to trade your tribe rifles for some of your zebras.<br>Recently, there have been some highly wanted criminals that trade weapons and drugs on the black market.<br>The problem is, you don't know if that's them.<br>Do you trade?<br>What about decline the offer?<br>Or do you report them to the authorities?<br><br>1- Trade; 2- Decline the trade; 3- Report them to the authorities<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_6");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_4" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to play a game with the rest of your tribe.<br>Everyone has a good time and you guys have an awesome feast.<br>There is a hunting challenge that your tribe is having.<br>The challenge is to go hunt The Mighty Lion!<br>Do you want to go hunt The Mighty Lion with your tribe to win the challenge?<br><br>1- Yes; 2- No<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_7");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_5" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to trade.<br>They trade you guns.<br>Do you want to go hunt The Mighty Lion?<br><br>1- Yes; 2- No<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_8");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_5" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen not to trade.<br>Because of this they want to kill you.<br>Do you escape?<br><br>1- Find out!<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_9");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_6" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to trade.<br>Luckily, these aren't the criminals that are wanted.<br>A couple months later the white men settle here.<br>People keep on flooding into the white men's settlement.<br>Because of this your village becomes rich.<br>" + victory_level;
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_6" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to decline the trade.<br>Unfortunately, these people have smallpox.<br>They transmit it to your tribe.<br>Because your tribe doesn't have any immunity against smallpox your whole tribe dies!<br>" + death_level;
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_6" && choice == "3")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to report them to the authorities.<br>These guys turn out to be the wanted criminals after all.<br>Your tribe gains importance in the African community because you turned these criminals into the authorities.<br>Do you want to go hunt The Mighty Lion?<br><br>1- Yes; 2- No<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "hunter_10");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "hunter_7" && choice == "1")
            {
                localStorage.setItem("character", "the_mighty_lion");
                localStorage.removeItem("choice");
                localStorage.removeItem("idx");
                location.reload();
            }

            if (idx == "hunter_7" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen not to hunt The Mighty Lion.<br>Unfortunately, you die from malaria.<br>" + death_level;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_8" && choice == "1")
            {
                localStorage.setItem("character", "the_mighty_lion");
                localStorage.removeItem("choice");
                localStorage.removeItem("idx");
                location.reload();
            }

            if (idx == "hunter_8" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen not to hunt The Mighty Lion.<br>Unfortunately, a random lightning bolt from out of nowhere, probably from Zeus, kills you.<br>" + death_level;
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_9" && choice == "1" && rand == 1)
            {
                document.getElementById("my_text").innerHTML = "Unfortunately, you don't escape.<br>They kill you on the spot with a feather.<br>" + death_level;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_9" && choice == "1" && rand == 2)
            {
                document.getElementById("my_text").innerHTML = "You manage to escape.<br>You live a long and prosperous life!<br>" + victory_level;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "hunter_10" && choice == "1")
            {
                localStorage.setItem("character", "the_mighty_lion");
                localStorage.removeItem("choice");
                localStorage.removeItem("idx");
                location.reload();
            }

            if (idx == "hunter_10" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen not to hunt The Mighty Lion.<br>Unfortunately, a Chandra Planeswalker burns you to death!<br>" + death_level;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }
        }
    }
}

function the_mighty_lion()
{
    let rand = Math.floor(Math.random() * 2 ) + 1;

    let user_name = localStorage.getItem("user_name");
    let death_level = localStorage.getItem("death_level");
    let victory_level = localStorage.getItem("victory_level");
    let choice = localStorage.getItem("choice");
    let idx = localStorage.getItem("idx");

    if (choice == null)
    {
        document.getElementById("my_text").innerHTML = "You have chosen to hunt The Mighty Lion.<br>You have been on your journey for about a week now.<br>The trail splits off into three sections.<br>Do you choose to go through the canyon?<br>How about the prairie?<br>Or what about continuing on through the forest?<br><br>1- Canyon; 2- Prairie; 3- Forest<br>Make your choice " + user_name + ":<br>";
        let user_input = document.getElementById("choice_field").value;
        if (user_input.length > 0)
        {
            localStorage.setItem("idx", "the_mighty_lion_1");
            localStorage.setItem("choice", user_input);
        }
    }

    else
    {
        if (choice.length > 0)
        {
            if (idx == "the_mighty_lion_1" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go through the canyon!<br>The canyon is the quickest route to The Mighty Lion.<br>Unfortunately, you're almost out of the canyon when a flash flood occurs.<br>You get wiped away instantly and you drown to death.<br>" + death_level;
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "the_mighty_lion_1" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go through the prairie!<br>Which way do you travel?<br><br>1- Left; 2- Right<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "the_mighty_lion_2");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "the_mighty_lion_1" && choice == "3")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go through the forest!<br>You see a river.<br>Do you drink from it?<br><br>1- Yes; 2- No<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "the_mighty_lion_3");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "the_mighty_lion_2" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go left.<br>Unfortunately, there are hyenas in front of you after only about an hour of walking.<br>They see you and kill you.<br>" + death_level;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "the_mighty_lion_2" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to go right.<br>There are zebras in front of you after only about an hour of walking.<br>Do you kill them for food?<br><br>1- Yes; 2- No<br>Make your choice " + user_name + ":<br>";
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "the_mighty_lion_4");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }

            if (idx == "the_mighty_lion_3" && choice == "1")
            {
                localStorage.setItem("character", "the_mighty_lion_terrain");
                localStorage.removeItem("choice");
                localStorage.removeItem("idx");
                location.reload();
            }

            if (idx == "the_mighty_lion_3" && choice == "2")
            {
                document.getElementById("my_text").innerHTML = "You have chosen not to drink from the river.<br>Your fellow warriors have.<br>The river doesn't make them sick because the river comes from a far off glacier.<br>Unfortunately, you cross the river and find no more water sources.<br>You die from dehydration.<br>" + death_level
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.removeItem("character");
                    localStorage.removeItem("choice");
                    localStorage.removeItem("idx");
                    location.reload();
                });
            }

            if (idx == "the_mighty_lion_4" && choice == "1")
            {
                document.getElementById("my_text").innerHTML = "You have chosen to kill the zebras.<br>Because you have chosen to do this you don't go hungry.<br>Night falls.<br>Do you sleep on the ground or in a tree?<br><br>1- Ground; 2- Tree<br>Make your choice " + user_name + ":<br>"
                user_input = document.getElementById("choice_field").value;
                document.querySelector("form").addEventListener("submit", function(event)
                {
                    localStorage.setItem("idx", "the_mighty_lion_5");
                    localStorage.setItem("choice", user_input);
                    location.reload();
                });
            }
        }
    }
}

function the_mighty_lion_terrain()
{
    let rand = Math.floor(Math.random() * 2 ) + 1;

    let user_name = localStorage.getItem("user_name");
    let death_level = localStorage.getItem("death_level");
    let victory_level = localStorage.getItem("victory_level");
    let choice = localStorage.getItem("choice");
    let idx = localStorage.getItem("idx");
}
